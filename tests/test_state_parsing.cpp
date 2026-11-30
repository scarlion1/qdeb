// Non-root sanity checks for the pure parsing helpers in DebPackageHandler.
//
// These exercise classifyStatus() (dpkg Status-field interpretation) and
// parseInstallError() (dpkg/apt error parsing) without requiring any package to
// be installed or any privileged command to run. Build with:
//   cmake -S . -B build -DQDEB_BUILD_TESTS=ON && cmake --build build
// then run ./build/qdeb_tests.

#include "../src/debpackagehandler.h"

#include <QString>

#include <cstdio>

namespace {
int g_failures = 0;

void check(bool condition, const char* label)
{
    if (condition) {
        std::printf("[PASS] %s\n", label);
    } else {
        std::printf("[FAIL] %s\n", label);
        ++g_failures;
    }
}
}

int main()
{
    // 1. A properly installed package.
    {
        const InstallationInfo info =
            DebPackageHandler::classifyStatus(QStringLiteral("install ok installed"), QStringLiteral("1.2.3"));
        check(info.installed, "installed: installed flag true");
        check(info.state == InstallationState::Installed, "installed: state Installed");
        check(info.stateText == QStringLiteral("Installed (1.2.3)"), "installed: state text");
    }

    // 2. The exact bug scenario: status reported but version empty => NOT installed.
    {
        const InstallationInfo info =
            DebPackageHandler::classifyStatus(QStringLiteral("install ok installed"), QString());
        check(!info.installed, "empty version: not installed");
    }

    // 3. dpkg-query returned nothing usable at all.
    {
        const InstallationInfo info = DebPackageHandler::classifyStatus(QString(), QString());
        check(!info.installed, "empty status: not installed");
    }

    // 4. Config files remain after a plain remove.
    {
        const InstallationInfo info =
            DebPackageHandler::classifyStatus(QStringLiteral("deinstall ok config-files"), QStringLiteral("1.2.3"));
        check(!info.installed, "config-files: not installed");
        check(info.state == InstallationState::ConfigFilesRemain, "config-files: state");
        check(info.stateText == QStringLiteral("Not installed (config files remain)"), "config-files: text");
    }

    // 5. Half-installed / interrupted state.
    {
        const InstallationInfo info =
            DebPackageHandler::classifyStatus(QStringLiteral("install ok half-installed"), QStringLiteral("1.2.3"));
        check(!info.installed, "half-installed: not installed");
        check(info.state == InstallationState::HalfInstalled, "half-installed: state");
    }

    // 6. Explicit not-installed.
    {
        const InstallationInfo info =
            DebPackageHandler::classifyStatus(QStringLiteral("unknown ok not-installed"), QString());
        check(!info.installed, "not-installed: not installed");
        check(info.state == InstallationState::NotInstalled, "not-installed: state");
    }

    // 7. The real file-conflict stderr from the bug report.
    {
        const QString stderrText = QStringLiteral(
            "dpkg: error processing archive /var/tmp/abacusai-app_2.5.4_amd64.deb (--install):\n"
            " trying to overwrite '/usr/share/applications/abacusai-desktop.desktop', which is also in "
            "package abacusai-app 1.106.21603\n"
            "Errors were encountered while processing:\n"
            " /var/tmp/abacusai-app_2.5.4_amd64.deb\n");
        const DebPackageHandler::InstallErrorInfo err = DebPackageHandler::parseInstallError(stderrText);
        check(err.hasFileConflict, "conflict: detected");
        check(err.conflictFile == QStringLiteral("/usr/share/applications/abacusai-desktop.desktop"),
              "conflict: file name");
        check(err.conflictPackage == QStringLiteral("abacusai-app"), "conflict: package name");
        check(err.conflictPackageVersion == QStringLiteral("1.106.21603"), "conflict: package version");
        check(err.archiveError, "conflict: archive error flag");
        check(!err.relevantLines.isEmpty(), "conflict: relevant lines captured");
    }

    // 7b. The older parenthesised conflict form.
    {
        const QString stderrText = QStringLiteral(
            " trying to overwrite '/usr/bin/foo', which is also in package bar (2.0.1)\n");
        const DebPackageHandler::InstallErrorInfo err = DebPackageHandler::parseInstallError(stderrText);
        check(err.hasFileConflict, "conflict(paren): detected");
        check(err.conflictPackage == QStringLiteral("bar"), "conflict(paren): package name");
        check(err.conflictPackageVersion == QStringLiteral("2.0.1"), "conflict(paren): package version");
    }

    // 8. Generic archive error without a file conflict.
    {
        const QString stderrText = QStringLiteral(
            "dpkg: error processing archive /tmp/foo.deb (--install):\n"
            " cannot access archive: No such file or directory\n"
            "Errors were encountered while processing:\n"
            " /tmp/foo.deb\n");
        const DebPackageHandler::InstallErrorInfo err = DebPackageHandler::parseInstallError(stderrText);
        check(!err.hasFileConflict, "generic: no file conflict");
        check(err.archiveError, "generic: archive error flag");
        check(!err.relevantLines.isEmpty(), "generic: relevant lines captured");
    }

    // 9. Combined stdout+stderr: apt errors on stdout, only W: warnings on stderr.
    {
        const QString stdOut = QStringLiteral(
            "Reading package lists...\n"
            "The following packages have unmet dependencies:\n"
            " foo : Depends: libbar (>= 2.0) but it is not installable\n");
        const QString stdErr = QStringLiteral(
            "W: Download is performed unsandboxed as root as file '/tmp/foo.deb' couldn't be accessed by user '_apt'.\n"
            "E: Unable to correct problems, you have held broken packages.\n");
        const DebPackageHandler::InstallErrorInfo err =
            DebPackageHandler::parseInstallError(stdOut + QStringLiteral("\n") + stdErr);
        check(!err.relevantLines.isEmpty(), "combined: relevant lines captured");
        check(err.relevantLines.contains(QStringLiteral("E: Unable to correct problems, you have held broken packages.")),
              "combined: E: line kept");
        check(err.relevantLines.contains(QStringLiteral("foo : Depends: libbar (>= 2.0) but it is not installable")),
              "combined: stdout dependency line kept");
        bool hasWarning = false;
        for (const QString& line : err.relevantLines) {
            hasWarning = hasWarning || line.startsWith(QStringLiteral("W:"));
        }
        check(!hasWarning, "combined: W: lines ignored when errors present");
    }

    // 10. Only warnings present: they are used as a fallback.
    {
        const DebPackageHandler::InstallErrorInfo err =
            DebPackageHandler::parseInstallError(QStringLiteral("W: something odd happened\n"));
        check(err.relevantLines.size() == 1, "warnings-only: warning shown as fallback");
    }

    // 11. File conflict reported on stdout (via apt) is still detected in combined text.
    {
        const QString stdOut = QStringLiteral(
            "Unpacking da-desktop (2.5.4) ...\n"
            "dpkg: error processing archive /var/tmp/abacusai-app_2.5.4_amd64.deb (--unpack):\n"
            " trying to overwrite '/usr/share/applications/abacusai-desktop.desktop', which is also in "
            "package abacusai-app 1.106.21603\n");
        const QString stdErr = QStringLiteral("W: Download is performed unsandboxed as root\n"
                                              "E: Sub-process /usr/bin/dpkg returned an error code (1)\n");
        const DebPackageHandler::InstallErrorInfo err =
            DebPackageHandler::parseInstallError(stdOut + QStringLiteral("\n") + stdErr);
        check(err.hasFileConflict, "combined conflict: detected");
        check(err.conflictPackage == QStringLiteral("abacusai-app"), "combined conflict: package name");
    }

    // 12. Action selection from version comparison (pure mapping).
    {
        using A = DebPackageHandler::InstallAction;
        check(DebPackageHandler::actionFromComparison(false, 1) == A::Install, "action: not installed -> Install");
        check(DebPackageHandler::actionFromComparison(true, 1) == A::Upgrade, "action: newer -> Upgrade");
        check(DebPackageHandler::actionFromComparison(true, 0) == A::Reinstall, "action: equal -> Reinstall");
        check(DebPackageHandler::actionFromComparison(true, -1) == A::Downgrade, "action: older -> Downgrade");
        check(DebPackageHandler::actionLabel(A::Upgrade) == QStringLiteral("Upgrade"), "label: Upgrade");
        check(DebPackageHandler::actionLabel(A::Install) == QStringLiteral("Install"), "label: Install");
    }

    // 13. dpkg --compare-versions backed comparison and end-to-end action selection.
    {
        using A = DebPackageHandler::InstallAction;
        check(DebPackageHandler::compareVersions(QStringLiteral("2.5.4"), QStringLiteral("1.106.21603")) == 1,
              "compare: 2.5.4 > 1.106.21603");
        check(DebPackageHandler::compareVersions(QStringLiteral("1.0~rc1"), QStringLiteral("1.0")) == -1,
              "compare: 1.0~rc1 < 1.0");
        check(DebPackageHandler::compareVersions(QStringLiteral("1:1.0"), QStringLiteral("2.0")) == 1,
              "compare: epoch 1:1.0 > 2.0");
        check(DebPackageHandler::compareVersions(QStringLiteral("1.0"), QStringLiteral("1.0")) == 0,
              "compare: equal");

        const InstallationInfo installed =
            DebPackageHandler::classifyStatus(QStringLiteral("install ok installed"), QStringLiteral("2.0-1"));
        const InstallationInfo residual =
            DebPackageHandler::classifyStatus(QStringLiteral("deinstall ok config-files"), QStringLiteral("2.0-1"));
        check(DebPackageHandler::determineInstallAction(QStringLiteral("2.1-1"), installed) == A::Upgrade,
              "determine: newer .deb -> Upgrade");
        check(DebPackageHandler::determineInstallAction(QStringLiteral("2.0-1"), installed) == A::Reinstall,
              "determine: same .deb -> Reinstall");
        check(DebPackageHandler::determineInstallAction(QStringLiteral("1.9-1"), installed) == A::Downgrade,
              "determine: older .deb -> Downgrade");
        check(DebPackageHandler::determineInstallAction(QStringLiteral("1.9-1"), residual) == A::Install,
              "determine: config-files only -> Install");
    }

    if (g_failures == 0) {
        std::printf("\nAll sanity checks passed.\n");
        return 0;
    }

    std::printf("\n%d sanity check(s) FAILED.\n", g_failures);
    return 1;
}
