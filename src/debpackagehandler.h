#pragma once

#include "packagehandler.h"

#include <QMap>
#include <QString>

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
    QStringList installArguments(InstallAction action) const;
    QStringList removeArguments() const;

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

private:
    struct CommandResult {
        int exitCode = -1;
        QString stdOut;
        QString stdErr;
        bool startFailed = false;
    };

    struct ParsedDependency {
        QString name;
        QString versionConstraint;
    };

    static CommandResult runCommand(const QString& program, const QStringList& args, int timeoutMs = 30000);
    static QString shellQuote(const QString& text);
    static QMap<QString, QString> parseControlFields(const QString& controlText);

    static QList<QString> splitDependencyGroups(const QString& dependencyLine);
    static QList<ParsedDependency> splitAlternatives(const QString& dependencyGroup);
    bool checkSingleDependency(const ParsedDependency& dep, QString* installedVersion, QString* errorMessage) const;

    void recordCommand(const QString& program, const QStringList& args, const CommandResult& result) const;

    bool canOpenAsDeb(QString* errorMessage) const;
    void populateMetadataFromControl(const QMap<QString, QString>& fields);

    QString m_packageFilePath;
    PackageMetadata m_metadata;
    mutable QString m_commandOutput;
};
