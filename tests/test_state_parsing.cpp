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

    if (g_failures == 0) {
        std::printf("\nAll sanity checks passed.\n");
        return 0;
    }

    std::printf("\n%d sanity check(s) FAILED.\n", g_failures);
    return 1;
}
