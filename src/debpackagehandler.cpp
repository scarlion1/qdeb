#include "debpackagehandler.h"

#include <QDateTime>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

namespace {
QString field(const QMap<QString, QString>& fields, const QString& key)
{
    return fields.value(key).trimmed();
}
}

DebPackageHandler::CommandResult DebPackageHandler::runCommand(const QString& program, const QStringList& args, int timeoutMs)
{
    CommandResult result;

    QProcess process;
    process.start(program, args);

    if (!process.waitForStarted(5000)) {
        result.startFailed = true;
        result.stdErr = process.errorString();
        return result;
    }

    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished();
        result.stdErr = QStringLiteral("Command timed out: %1").arg(program);
        return result;
    }

    result.exitCode = process.exitCode();
    result.stdOut = QString::fromLocal8Bit(process.readAllStandardOutput());
    result.stdErr = QString::fromLocal8Bit(process.readAllStandardError());
    return result;
}

QString DebPackageHandler::takeCommandOutput()
{
    const QString output = m_commandOutput;
    m_commandOutput.clear();
    return output;
}

void DebPackageHandler::recordCommand(const QString& program, const QStringList& args, const CommandResult& result) const
{
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
    QString entry = QStringLiteral("[%1] $ %2").arg(timestamp, program);
    for (const QString& arg : args) {
        entry.append(' ');
        entry.append(arg);
    }

    if (result.startFailed) {
        entry.append(QStringLiteral("\n[error] Failed to start command: %1").arg(result.stdErr.trimmed()));
    } else {
        entry.append(QStringLiteral("\n[exit] %1").arg(result.exitCode));
        if (!result.stdOut.trimmed().isEmpty()) {
            entry.append(QStringLiteral("\n[stdout]\n%1").arg(result.stdOut.trimmed()));
        }
        if (!result.stdErr.trimmed().isEmpty()) {
            entry.append(QStringLiteral("\n[stderr]\n%1").arg(result.stdErr.trimmed()));
        }
    }

    entry.append(QStringLiteral("\n"));

    if (!m_commandOutput.isEmpty()) {
        m_commandOutput.append(QStringLiteral("\n"));
    }
    m_commandOutput.append(entry);
}

QString DebPackageHandler::shellQuote(const QString& text)
{
    QString escaped = text;
    escaped.replace('\'', QStringLiteral("'\\''"));
    return QStringLiteral("'%1'").arg(escaped);
}

QMap<QString, QString> DebPackageHandler::parseControlFields(const QString& controlText)
{
    QMap<QString, QString> fields;
    QString currentKey;

    const QStringList lines = controlText.split('\n');
    for (const QString& line : lines) {
        if (line.isEmpty()) {
            continue;
        }

        if (line.startsWith(' ') && !currentKey.isEmpty()) {
            QString currentValue = fields.value(currentKey);
            if (!currentValue.isEmpty()) {
                currentValue.append('\n');
            }
            currentValue.append(line.mid(1));
            fields.insert(currentKey, currentValue);
            continue;
        }

        const int colonIndex = line.indexOf(':');
        if (colonIndex <= 0) {
            continue;
        }

        currentKey = line.left(colonIndex).trimmed();
        const QString value = line.mid(colonIndex + 1).trimmed();
        fields.insert(currentKey, value);
    }

    return fields;
}

QList<QString> DebPackageHandler::splitDependencyGroups(const QString& dependencyLine)
{
    QList<QString> groups;
    if (dependencyLine.trimmed().isEmpty()) {
        return groups;
    }

    for (const QString& group : dependencyLine.split(',', Qt::SkipEmptyParts)) {
        groups.append(group.trimmed());
    }
    return groups;
}

QList<DebPackageHandler::ParsedDependency> DebPackageHandler::splitAlternatives(const QString& dependencyGroup)
{
    QList<ParsedDependency> deps;
    static const QRegularExpression depRegex(R"(^\s*([A-Za-z0-9.+-]+)(?:\s*\(([^)]+)\))?\s*$)");

    for (const QString& alt : dependencyGroup.split('|', Qt::SkipEmptyParts)) {
        const QString trimmed = alt.trimmed();
        const QRegularExpressionMatch match = depRegex.match(trimmed);
        if (!match.hasMatch()) {
            continue;
        }

        ParsedDependency dep;
        dep.name = match.captured(1).trimmed();
        dep.versionConstraint = match.captured(2).trimmed();
        deps.append(dep);
    }

    return deps;
}

bool DebPackageHandler::checkSingleDependency(const ParsedDependency& dep, QString* installedVersion, QString* errorMessage) const
{
    if (installedVersion) {
        installedVersion->clear();
    }

    const QStringList installedArgs = {QStringLiteral("-W"), QStringLiteral("-f=${Version}"), dep.name};
    CommandResult installed = runCommand(QStringLiteral("dpkg-query"), installedArgs, 10000);
    recordCommand(QStringLiteral("dpkg-query"), installedArgs, installed);

    if (installed.startFailed) {
        if (errorMessage) {
            *errorMessage = installed.stdErr;
        }
        return false;
    }

    if (installed.exitCode != 0) {
        return false;
    }

    const QString version = installed.stdOut.trimmed();
    if (installedVersion) {
        *installedVersion = version;
    }

    if (dep.versionConstraint.isEmpty()) {
        return true;
    }

    QStringList pieces = dep.versionConstraint.split(' ', Qt::SkipEmptyParts);
    if (pieces.size() != 2) {
        pieces = dep.versionConstraint.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    }

    if (pieces.size() != 2) {
        return true;
    }

    const QString op = pieces.at(0).trimmed();
    const QString requiredVersion = pieces.at(1).trimmed();

    const QStringList compareArgs = {QStringLiteral("--compare-versions"), version, op, requiredVersion};
    CommandResult compare = runCommand(QStringLiteral("dpkg"), compareArgs, 10000);
    recordCommand(QStringLiteral("dpkg"), compareArgs, compare);

    if (compare.startFailed) {
        if (errorMessage) {
            *errorMessage = compare.stdErr;
        }
        return false;
    }

    return compare.exitCode == 0;
}

bool DebPackageHandler::canOpenAsDeb(QString* errorMessage) const
{
    if (m_packageFilePath.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("No package file selected.");
        }
        return false;
    }

    QFileInfo info(m_packageFilePath);
    if (!info.exists() || !info.isFile()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Package file does not exist: %1").arg(m_packageFilePath);
        }
        return false;
    }

    const QStringList verifyArgs = {QStringLiteral("-I"), m_packageFilePath};
    CommandResult verify = runCommand(QStringLiteral("dpkg-deb"), verifyArgs, 10000);
    recordCommand(QStringLiteral("dpkg-deb"), verifyArgs, verify);
    if (verify.startFailed) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to execute dpkg-deb: %1").arg(verify.stdErr);
        }
        return false;
    }

    if (verify.exitCode != 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Invalid .deb package: %1").arg(verify.stdErr.trimmed());
        }
        return false;
    }

    return true;
}

void DebPackageHandler::populateMetadataFromControl(const QMap<QString, QString>& fields)
{
    m_metadata.packageName = field(fields, QStringLiteral("Package"));
    m_metadata.version = field(fields, QStringLiteral("Version"));
    m_metadata.architecture = field(fields, QStringLiteral("Architecture"));
    m_metadata.maintainer = field(fields, QStringLiteral("Maintainer"));
    m_metadata.section = field(fields, QStringLiteral("Section"));
    m_metadata.priority = field(fields, QStringLiteral("Priority"));
    m_metadata.homepage = field(fields, QStringLiteral("Homepage"));
    m_metadata.installedSize = field(fields, QStringLiteral("Installed-Size"));
    m_metadata.depends = field(fields, QStringLiteral("Depends"));
    m_metadata.preDepends = field(fields, QStringLiteral("Pre-Depends"));
    m_metadata.recommends = field(fields, QStringLiteral("Recommends"));
    m_metadata.suggests = field(fields, QStringLiteral("Suggests"));
    m_metadata.conflicts = field(fields, QStringLiteral("Conflicts"));
    m_metadata.provides = field(fields, QStringLiteral("Provides"));
    m_metadata.description = field(fields, QStringLiteral("Description"));
}

bool DebPackageHandler::loadPackage(const QString& packageFilePath, QString* errorMessage)
{
    m_packageFilePath = packageFilePath;
    m_metadata = {};

    if (!canOpenAsDeb(errorMessage)) {
        return false;
    }

    const QStringList controlArgs = {QStringLiteral("-f"), m_packageFilePath};
    CommandResult control = runCommand(QStringLiteral("dpkg-deb"), controlArgs, 10000);
    recordCommand(QStringLiteral("dpkg-deb"), controlArgs, control);
    if (control.startFailed) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to execute dpkg-deb: %1").arg(control.stdErr);
        }
        return false;
    }

    if (control.exitCode != 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not parse package metadata: %1").arg(control.stdErr.trimmed());
        }
        return false;
    }

    const QMap<QString, QString> fields = parseControlFields(control.stdOut);
    populateMetadataFromControl(fields);

    if (m_metadata.packageName.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("The package metadata did not include a package name.");
        }
        return false;
    }

    return true;
}

PackageMetadata DebPackageHandler::metadata() const
{
    return m_metadata;
}

QList<DependencyStatus> DebPackageHandler::checkDependencies(QString* errorMessage) const
{
    QList<DependencyStatus> statuses;
    if (!errorMessage) {
        QString tmp;
        errorMessage = &tmp;
    }
    errorMessage->clear();

    const QString mergedDepends =
        m_metadata.preDepends.isEmpty() ? m_metadata.depends
                                        : QStringLiteral("%1, %2").arg(m_metadata.preDepends, m_metadata.depends);

    for (const QString& group : splitDependencyGroups(mergedDepends)) {
        DependencyStatus status;
        status.raw = group;

        const QList<ParsedDependency> alternatives = splitAlternatives(group);
        if (alternatives.isEmpty()) {
            status.name = group;
            status.versionConstraint = QStringLiteral("(unparsed)");
            status.satisfied = false;
            statuses.append(status);
            continue;
        }

        bool satisfied = false;
        QString firstName;
        QString constraintDisplay;

        for (const ParsedDependency& dep : alternatives) {
            if (firstName.isEmpty()) {
                firstName = dep.name;
                constraintDisplay = dep.versionConstraint;
            }

            QString installedVersion;
            QString depError;
            const bool depSatisfied = checkSingleDependency(dep, &installedVersion, &depError);

            if (!depError.isEmpty() && errorMessage->isEmpty()) {
                *errorMessage = depError;
            }

            if (depSatisfied) {
                status.name = dep.name;
                status.versionConstraint = dep.versionConstraint;
                status.installedVersion = installedVersion;
                status.satisfied = true;
                satisfied = true;
                break;
            }

            if (status.installedVersion.isEmpty() && !installedVersion.isEmpty()) {
                status.installedVersion = installedVersion;
            }
        }

        if (!satisfied) {
            status.name = firstName;
            status.versionConstraint = constraintDisplay;
            status.satisfied = false;
        }

        statuses.append(status);
    }

    return statuses;
}

QStringList DebPackageHandler::listFiles(QString* errorMessage) const
{
    QStringList files;

    const QStringList contentArgs = {QStringLiteral("-c"), m_packageFilePath};
    CommandResult content = runCommand(QStringLiteral("dpkg-deb"), contentArgs, 20000);
    recordCommand(QStringLiteral("dpkg-deb"), contentArgs, content);
    if (content.startFailed) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to execute dpkg-deb: %1").arg(content.stdErr);
        }
        return files;
    }

    if (content.exitCode != 0) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Could not list package files: %1").arg(content.stdErr.trimmed());
        }
        return files;
    }

    static const QRegularExpression fileRegex(R"(\s(\.?/.+)$)");

    const QStringList lines = content.stdOut.split('\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QRegularExpressionMatch match = fileRegex.match(line);
        if (!match.hasMatch()) {
            continue;
        }

        QString path = match.captured(1).trimmed();
        if (path.startsWith(QStringLiteral("./"))) {
            path = path.mid(1);
        }
        files.append(path);
    }

    return files;
}

bool DebPackageHandler::isInstalled(QString* installedVersion, QString* errorMessage) const
{
    if (installedVersion) {
        installedVersion->clear();
    }

    if (m_metadata.packageName.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("No package loaded.");
        }
        return false;
    }

    const QStringList queryArgs = {QStringLiteral("-W"), QStringLiteral("-f=${Version}"), m_metadata.packageName};
    CommandResult query = runCommand(QStringLiteral("dpkg-query"), queryArgs, 10000);
    recordCommand(QStringLiteral("dpkg-query"), queryArgs, query);

    if (query.startFailed) {
        if (errorMessage) {
            *errorMessage = query.stdErr;
        }
        return false;
    }

    if (query.exitCode != 0) {
        return false;
    }

    if (installedVersion) {
        *installedVersion = query.stdOut.trimmed();
    }

    return true;
}

QString DebPackageHandler::packageFilePath() const
{
    return m_packageFilePath;
}

QString DebPackageHandler::installCommand() const
{
    if (m_packageFilePath.isEmpty()) {
        return {};
    }

    // Use apt-get -f install for dependency fixes after direct dpkg install.
    return QStringLiteral("pkexec sh -c \"dpkg -i %1 || apt-get install -f -y\"")
        .arg(shellQuote(m_packageFilePath));
}

QString DebPackageHandler::removeCommand() const
{
    if (m_metadata.packageName.isEmpty()) {
        return {};
    }

    return QStringLiteral("pkexec apt-get remove -y %1").arg(shellQuote(m_metadata.packageName));
}
