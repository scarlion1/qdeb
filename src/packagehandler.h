#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct DependencyStatus {
    QString raw;
    QString name;
    QString versionConstraint;
    QString installedVersion;
    QString providedBy;          // Installed package satisfying it via Provides (empty if real package).
    bool satisfied = false;
    bool versionMismatch = false; // Installed, but no installed version satisfies the constraint.
    bool unparsed = false;        // The dependency text could not be parsed.
};

enum class InstallationState {
    NotInstalled,
    Installed,
    ConfigFilesRemain,
    HalfInstalled,
    Unknown
};

struct InstallationInfo {
    InstallationState state = InstallationState::NotInstalled;
    QString version;     // Installed version (only meaningful when installed).
    QString statusField; // Raw dpkg "Status" field, e.g. "install ok installed".
    QString stateText;   // Human-readable description for the UI.
    bool installed = false; // True only when status is "install ok installed" and version is non-empty.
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
    virtual InstallationInfo installationInfo(QString* errorMessage) const = 0;
    virtual QString packageFilePath() const = 0;

    virtual QString installCommand() const = 0;
    virtual QString removeCommand() const = 0;
};
