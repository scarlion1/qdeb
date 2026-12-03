#pragma once

#include "packagehandler.h"

#include <QHash>
#include <QMap>
#include <QString>

#include <functional>

class DebPackageHandler : public PackageHandler {
public:
    bool loadPackage(const QString& packageFilePath, QString* errorMessage) override;
    PackageMetadata metadata() const override;
    QList<DependencyStatus> checkDependencies(QString* errorMessage) const override;
    QStringList listFiles(QString* errorMessage) const override;
    bool isInstalled(QString* installedVersion, QString* errorMessage) const override;
    InstallationInfo installationInfo(QString* errorMessage) const override;
    QString packageFilePath() const override;

    QString installCommand() const override;
    QString removeCommand() const override;

    QString takeCommandOutput();

    // What installing the loaded .deb would do relative to the installed version.
    enum class InstallAction {
        Install,
        Upgrade,
        Reinstall,
        Downgrade
    };

    // Argument vectors (argv[0] is the program) for the privileged operations.
    // Passed directly to QProcess, so no shell quoting is involved.
    // allowRemovals=false adds --no-remove, so apt aborts instead of removing
    // any package the user was not shown beforehand.
    QStringList installArguments(InstallAction action, bool allowRemovals = false) const;
    QStringList removeArguments() const;

    // --- Dry run (apt-get -s), run as the normal user before any change ---

    struct PlannedChange {
        QString package;
        QString oldVersion;   // Empty for a new install.
        QString newVersion;   // Empty for a removal.
    };
    struct SimulationResult {
        bool ok = false;
        QList<PlannedChange> installs;  // New, upgraded, downgraded and reinstalled packages.
        QList<PlannedChange> removals;
        QStringList errorLines;         // apt's explanation when the dry run fails.
    };
    QStringList simulateInstallArguments(InstallAction action) const;
    QStringList simulateRemoveArguments() const;
    // Runs a simulate*Arguments() vector and records it in the command log.
    SimulationResult simulate(const QStringList& argv) const;
    // Parses the Inst/Remv lines of `apt-get -s` output. Pure, exposed for testing.
    static SimulationResult parseSimulation(const QString& output, int exitCode);

    // Shell-quoted rendering of an argument vector, for display only.
    static QString displayCommandLine(const QStringList& argv);

    // Compare two Debian versions with `dpkg --compare-versions`.
    // Returns -1 if a < b, 0 if equal, 1 if a > b.
    static int compareVersions(const QString& a, const QString& b);
    // Map installed state + comparison result (.deb vs installed) to an action. Pure.
    static InstallAction actionFromComparison(bool installed, int debVsInstalled);
    // Determine the action for a .deb version against the current installation state.
    static InstallAction determineInstallAction(const QString& debVersion, const InstallationInfo& info);
    static QString actionLabel(InstallAction action);

    // Result of parsing dpkg/apt error output from a failed install.
    struct InstallErrorInfo {
        bool hasFileConflict = false;     // "trying to overwrite ... which is also in package ..."
        QString conflictFile;             // The file that could not be overwritten.
        QString conflictPackage;          // Package that already owns the file.
        QString conflictPackageVersion;   // Version of the conflicting package (may be empty).
        bool archiveError = false;        // "error processing archive" / "Errors were encountered".
        QStringList relevantLines;        // Significant dpkg/apt error lines for display.
    };
    // Expects the combined stdout + stderr of the operation, since apt-get
    // writes many errors to stdout. "W:" warnings are ignored when real
    // "E:"/"dpkg:" error lines are present.
    static InstallErrorInfo parseInstallError(const QString& output);

    // Classify a dpkg "Status" field (e.g. "install ok installed") and version
    // into an InstallationInfo. Pure function, exposed for testing.
    static InstallationInfo classifyStatus(const QString& statusField, const QString& version);

    // --- Dependency resolution (pure helpers, exposed for testing) ---

    struct ParsedDependency {
        QString name;
        QString versionConstraint; // e.g. ">= 2.0" (empty when unversioned)
    };

    struct ProvidesEntry {
        QString name;
        QString version; // Only set for versioned provides: "name (= version)".
    };

    struct InstalledPackage {
        QString name;
        QString statusAbbrev; // ${db:Status-Abbrev}, e.g. "ii ", "rc ", "un ".
        QString version;
        QList<ProvidesEntry> provides;
        bool installed = false;
    };

    struct ProviderRef {
        QString packageName;     // The installed package that provides the name.
        QString packageVersion;  // Its version.
        QString providedVersion; // Version in the Provides entry (empty if unversioned).
    };

    // Snapshot of the dpkg database, loaded once per dependency check.
    struct PackageDatabase {
        QHash<QString, InstalledPackage> packages;      // By package name (installed instance preferred).
        QHash<QString, QList<ProviderRef>> providers;   // Virtual name -> installed providers only.
    };

    struct DependencyMatch {
        bool satisfied = false;
        bool versionMismatch = false;
        QString installedVersion;
        QString providedBy;
    };

    // Returns true if `version op required` holds (op is a Debian relation, e.g. ">=").
    using VersionPredicate = std::function<bool(const QString& version, const QString& op, const QString& required)>;

    // True when a ${db:Status-Abbrev} value means the package is installed ("ii", "hi").
    static bool isInstalledStatusAbbrev(const QString& abbrev);
    static QList<ProvidesEntry> parseProvides(const QString& providesField);
    // Parses output of: dpkg-query -W -f='${Package}\t${db:Status-Abbrev}\t${Version}\t${Provides}\n'
    static PackageDatabase parsePackageDatabase(const QString& dpkgQueryOutput);
    static QList<ParsedDependency> splitAlternatives(const QString& dependencyGroup);
    // Splits "op version" (with or without space). Returns false if unparseable.
    static bool splitConstraint(const QString& constraint, QString* op, QString* version);
    static DependencyMatch matchDependency(const ParsedDependency& dep, const PackageDatabase& db,
                                           const VersionPredicate& satisfies);
    // Resolve one dependency group ("a | b (>= 1)") against the database.
    static DependencyStatus resolveDependencyGroup(const QString& group, const PackageDatabase& db,
                                                   const VersionPredicate& satisfies);

private:
    struct CommandResult {
        int exitCode = -1;
        QString stdOut;
        QString stdErr;
        bool startFailed = false;
    };

    static CommandResult runCommand(const QString& program, const QStringList& args, int timeoutMs = 30000);
    static QString shellQuote(const QString& text);
    static QMap<QString, QString> parseControlFields(const QString& controlText);

    static QList<QString> splitDependencyGroups(const QString& dependencyLine);
    PackageDatabase loadPackageDatabase(QString* errorMessage) const;
    bool versionSatisfies(const QString& version, const QString& op, const QString& required) const;

    void recordCommand(const QString& program, const QStringList& args, const CommandResult& result) const;

    bool canOpenAsDeb(QString* errorMessage) const;
    void populateMetadataFromControl(const QMap<QString, QString>& fields);

    QString m_packageFilePath;
    PackageMetadata m_metadata;
    mutable QString m_commandOutput;
};
