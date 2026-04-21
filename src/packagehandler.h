#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct DependencyStatus {
    QString raw;
    QString name;
    QString versionConstraint;
    QString installedVersion;
    bool satisfied = false;
};

struct PackageMetadata {
    QString packageName;
    QString version;
    QString architecture;
    QString maintainer;
    QString section;
    QString priority;
    QString homepage;
    QString installedSize;
    QString depends;
    QString preDepends;
    QString recommends;
    QString suggests;
    QString conflicts;
    QString provides;
    QString description;
};

class PackageHandler {
public:
    virtual ~PackageHandler() = default;

    virtual bool loadPackage(const QString& packageFilePath, QString* errorMessage) = 0;
    virtual PackageMetadata metadata() const = 0;
    virtual QList<DependencyStatus> checkDependencies(QString* errorMessage) const = 0;
    virtual QStringList listFiles(QString* errorMessage) const = 0;
    virtual bool isInstalled(QString* installedVersion, QString* errorMessage) const = 0;
    virtual QString packageFilePath() const = 0;

    virtual QString installCommand() const = 0;
    virtual QString removeCommand() const = 0;
};
