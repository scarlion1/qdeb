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
    QString packageFilePath() const override;

    QString installCommand() const override;
    QString removeCommand() const override;

    QString takeCommandOutput();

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
