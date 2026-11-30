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

    // Result of parsing dpkg/apt error output from a failed install.
    struct InstallErrorInfo {
        bool hasFileConflict = false;     // "trying to overwrite ... which is also in package ..."
        QString conflictFile;             // The file that could not be overwritten.
        QString conflictPackage;          // Package that already owns the file.
        QString conflictPackageVersion;   // Version of the conflicting package (may be empty).
        bool archiveError = false;        // "error processing archive" / "Errors were encountered".
        QStringList relevantLines;        // Significant dpkg/apt error lines for display.
    };
    static InstallErrorInfo parseInstallError(const QString& stdErr);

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
