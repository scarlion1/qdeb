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

    // 14. Dependency resolution against a canned dpkg database.
    {
        using D = DebPackageHandler;
        const QString dbText = QStringLiteral(
            "libgtk-3-0\tun \t\t\n"                                                  // known, not installed
            "libgtk-3-0t64\tii \t3.24.43-5\tlibgtk-3-0 (= 3.24.43-5)\n"            // t64 versioned provide
            "libatspi2.0-0\tpn \t\t\n"
            "libatspi2.0-0t64\tii \t2.54.0-1\tlibatspi2.0-0\n"                       // unversioned provide
            "libnotify4\tii \t0.8.9-1\t\n"
            "oldlib\trc \t1.0-1\t\n"                                                 // config-files only
            "brokenlib\tiF \t1.0-1\t\n"                                              // half-configured
            "heldlib\thi \t2.0-1\t\n"                                                // on hold, installed
            "mta-pkg\tii \t4.0\tmail-transport-agent, default-mta\n"
            "libc6\tii \t2.40-1\t\n"
            "libc6\tun \t\t\n");                                                     // second arch instance
        const D::PackageDatabase db = D::parsePackageDatabase(dbText);
        const D::VersionPredicate cmp = [](const QString& v, const QString& op, const QString& req) {
            const int c = D::compareVersions(v, req);
            if (op == QStringLiteral(">=")) return c >= 0;
            if (op == QStringLiteral("<=")) return c <= 0;
            if (op == QStringLiteral(">>")) return c > 0;
            if (op == QStringLiteral("<<")) return c < 0;
            return c == 0;
        };

        check(D::isInstalledStatusAbbrev(QStringLiteral("ii ")), "abbrev: ii installed");
        check(D::isInstalledStatusAbbrev(QStringLiteral("hi ")), "abbrev: hi installed");
        check(!D::isInstalledStatusAbbrev(QStringLiteral("rc ")), "abbrev: rc not installed");
        check(!D::isInstalledStatusAbbrev(QStringLiteral("un ")), "abbrev: un not installed");
        check(!D::isInstalledStatusAbbrev(QStringLiteral("iF ")), "abbrev: iF not installed");
        check(!D::isInstalledStatusAbbrev(QStringLiteral("iiR")), "abbrev: reinst-required not installed");

        const QList<D::ProvidesEntry> prov =
            D::parseProvides(QStringLiteral("foo (= 1.2), bar, baz:any (=3)"));
        check(prov.size() == 3, "provides: three entries");
        check(prov.value(0).name == QStringLiteral("foo") && prov.value(0).version == QStringLiteral("1.2"),
              "provides: versioned entry");
        check(prov.value(1).name == QStringLiteral("bar") && prov.value(1).version.isEmpty(),
              "provides: unversioned entry");
        check(prov.value(2).name == QStringLiteral("baz") && prov.value(2).version == QStringLiteral("3"),
              "provides: arch-qualified entry");

        DependencyStatus s = D::resolveDependencyGroup(QStringLiteral("libgtk-3-0"), db, cmp);
        check(s.satisfied && s.providedBy == QStringLiteral("libgtk-3-0t64"),
              "dep: libgtk-3-0 satisfied via t64 provider");
        check(s.installedVersion == QStringLiteral("3.24.43-5"), "dep: provided version shown");

        s = D::resolveDependencyGroup(QStringLiteral("libgtk-3-0 (>= 3.24)"), db, cmp);
        check(s.satisfied, "dep: versioned dep satisfied by versioned provide");

        s = D::resolveDependencyGroup(QStringLiteral("libgtk-3-0 (>= 4.0)"), db, cmp);
        check(!s.satisfied && s.versionMismatch, "dep: versioned provide too old -> mismatch");

        s = D::resolveDependencyGroup(QStringLiteral("libatspi2.0-0"), db, cmp);
        check(s.satisfied && s.providedBy == QStringLiteral("libatspi2.0-0t64")
                  && s.installedVersion == QStringLiteral("2.54.0-1"),
              "dep: unversioned provide satisfies unversioned dep");

        s = D::resolveDependencyGroup(QStringLiteral("libatspi2.0-0 (>= 2.0)"), db, cmp);
        check(!s.satisfied, "dep: unversioned provide does NOT satisfy versioned dep");

        s = D::resolveDependencyGroup(QStringLiteral("libnotify4 (>= 0.7)"), db, cmp);
        check(s.satisfied && s.providedBy.isEmpty() && s.installedVersion == QStringLiteral("0.8.9-1"),
              "dep: real installed package satisfies");

        s = D::resolveDependencyGroup(QStringLiteral("libnotify4 (>= 1.0)"), db, cmp);
        check(!s.satisfied && s.versionMismatch, "dep: real package too old -> mismatch");

        s = D::resolveDependencyGroup(QStringLiteral("oldlib"), db, cmp);
        check(!s.satisfied && !s.versionMismatch, "dep: config-files only -> missing");

        s = D::resolveDependencyGroup(QStringLiteral("brokenlib"), db, cmp);
        check(!s.satisfied, "dep: half-configured -> not satisfied");

        s = D::resolveDependencyGroup(QStringLiteral("heldlib"), db, cmp);
        check(s.satisfied, "dep: held installed package satisfies");

        s = D::resolveDependencyGroup(QStringLiteral("nonexistent"), db, cmp);
        check(!s.satisfied && !s.versionMismatch, "dep: unknown package -> missing");

        s = D::resolveDependencyGroup(QStringLiteral("exim4 | mail-transport-agent"), db, cmp);
        check(s.satisfied && s.name == QStringLiteral("mail-transport-agent")
                  && s.providedBy == QStringLiteral("mta-pkg"),
              "dep: alternative satisfied via provider");

        s = D::resolveDependencyGroup(QStringLiteral("nope1 | nope2"), db, cmp);
        check(!s.satisfied && s.name == QStringLiteral("nope1"), "dep: no alternative -> missing, first shown");

        s = D::resolveDependencyGroup(QStringLiteral("libc6 (>= 2.34)"), db, cmp);
        check(s.satisfied, "dep: multi-arch duplicate prefers installed instance");

        s = D::resolveDependencyGroup(QStringLiteral("python3:any (>=2.40)"), db, cmp);
        check(!s.unparsed, "dep: arch qualifier and unspaced constraint parse");

        QString op;
        QString ver;
        check(D::splitConstraint(QStringLiteral(">=2.0"), &op, &ver) && op == QStringLiteral(">=")
                  && ver == QStringLiteral("2.0"),
              "constraint: unspaced");
        check(D::splitConstraint(QStringLiteral("> 1"), &op, &ver) && op == QStringLiteral(">="),
              "constraint: obsolete > maps to >=");
    }

    // ---- apt-get -s dry-run parsing (real output from Debian 12) ----
    {
        using D = DebPackageHandler;
        const QString conflict = QStringLiteral(
            "NOTE: This is only a simulation!\n"
            "The following packages will be REMOVED:\n  nano\n"
            "The following NEW packages will be installed:\n  qdeb-conflict-test\n"
            "0 upgraded, 1 newly installed, 1 to remove and 0 not upgraded.\n"
            "Remv nano [7.2-1+deb12u1]\n"
            "Inst qdeb-conflict-test (1.0 local-deb [all])\n"
            "Conf qdeb-conflict-test (1.0 local-deb [all])\n");
        D::SimulationResult r = D::parseSimulation(conflict, 0);
        check(r.ok && r.removals.size() == 1 && r.removals[0].package == QStringLiteral("nano")
                  && r.removals[0].oldVersion == QStringLiteral("7.2-1+deb12u1"),
              "sim: conflict removal detected with version");
        check(r.installs.size() == 1 && r.installs[0].newVersion == QStringLiteral("1.0")
                  && r.installs[0].oldVersion.isEmpty(),
              "sim: new install has no old version");

        r = D::parseSimulation(QStringLiteral("Inst foo [0.9] (1.0 Debian:testing [amd64])\n"), 0);
        check(r.ok && r.installs.size() == 1 && r.installs[0].oldVersion == QStringLiteral("0.9")
                  && r.installs[0].newVersion == QStringLiteral("1.0") && r.removals.isEmpty(),
              "sim: upgrade old -> new");

        r = D::parseSimulation(QStringLiteral(
                                   "The following packages have unmet dependencies:\n"
                                   " qdeb : Depends: pkexec but it is not installable\n"
                                   "E: Unable to correct problems, you have held broken packages.\n"),
                               100);
        check(!r.ok && r.errorLines.size() == 3 && r.errorLines[1].startsWith(QStringLiteral("qdeb : Depends")),
              "sim: unmet dependencies explained");

        r = D::parseSimulation(QString(), 1);
        check(!r.ok && !r.errorLines.isEmpty(), "sim: silent failure still reported");
    }

    if (g_failures == 0) {
        std::printf("\nAll sanity checks passed.\n");
        return 0;
    }

    std::printf("\n%d sanity check(s) FAILED.\n", g_failures);
    return 1;
}
