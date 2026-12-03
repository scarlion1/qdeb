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
    // An optional architecture qualifier (e.g. "python3:any") is accepted and ignored.
    static const QRegularExpression depRegex(R"(^\s*([A-Za-z0-9.+-]+)(?::[A-Za-z0-9-]+)?(?:\s*\(([^)]+)\))?\s*$)");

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

bool DebPackageHandler::isInstalledStatusAbbrev(const QString& abbrev)
{
    // Second character is the current status; 'i' = installed. First is the
    // selection ('i' install, 'h' hold); a third char, if not blank, flags an error.
    if (abbrev.size() < 2 || abbrev.at(1) != QLatin1Char('i')) {
        return false;
    }
    const QChar want = abbrev.at(0);
    if (want != QLatin1Char('i') && want != QLatin1Char('h')) {
        return false;
    }
    return abbrev.size() < 3 || abbrev.at(2).isSpace();
}

QList<DebPackageHandler::ProvidesEntry> DebPackageHandler::parseProvides(const QString& providesField)
{
    QList<ProvidesEntry> entries;
    static const QRegularExpression entryRegex(
        R"(^\s*([A-Za-z0-9.+-]+)(?::[A-Za-z0-9-]+)?(?:\s*\(\s*=\s*([^)\s]+)\s*\))?\s*$)");

    for (const QString& part : providesField.split(',', Qt::SkipEmptyParts)) {
        const QRegularExpressionMatch match = entryRegex.match(part);
        if (!match.hasMatch()) {
            continue;
        }
        ProvidesEntry entry;
        entry.name = match.captured(1);
        entry.version = match.captured(2);
        entries.append(entry);
    }
    return entries;
}

DebPackageHandler::PackageDatabase DebPackageHandler::parsePackageDatabase(const QString& dpkgQueryOutput)
{
    PackageDatabase db;
    QList<InstalledPackage> records;

    for (const QString& line : dpkgQueryOutput.split('\n')) {
        const QStringList fields = line.split('\t');
        if (fields.size() < 4) {
            // A folded Provides field continues on the next line.
            if (!records.isEmpty() && !line.trimmed().isEmpty()) {
                records.last().provides.append(parseProvides(line));
            }
            continue;
        }

        InstalledPackage pkg;
        pkg.name = fields.at(0).trimmed();
        pkg.statusAbbrev = fields.at(1);
        pkg.version = fields.at(2).trimmed();
        pkg.provides = parseProvides(fields.mid(3).join(QLatin1Char(',')));
        pkg.installed = isInstalledStatusAbbrev(pkg.statusAbbrev) && !pkg.version.isEmpty();
        if (!pkg.name.isEmpty()) {
            records.append(pkg);
        }
    }

    for (const InstalledPackage& pkg : records) {
        // Multi-arch packages may be listed once per architecture; prefer the installed instance.
        const auto existing = db.packages.constFind(pkg.name);
        if (existing == db.packages.constEnd() || (!existing->installed && pkg.installed)) {
            db.packages.insert(pkg.name, pkg);
        }

        if (!pkg.installed) {
            continue;
        }
        for (const ProvidesEntry& entry : pkg.provides) {
            db.providers[entry.name].append({pkg.name, pkg.version, entry.version});
        }
    }

    return db;
}

bool DebPackageHandler::splitConstraint(const QString& constraint, QString* op, QString* version)
{
    static const QRegularExpression constraintRegex(R"(^\s*(<<|<=|>=|>>|=|<|>)\s*(\S+)\s*$)");
    const QRegularExpressionMatch match = constraintRegex.match(constraint);
    if (!match.hasMatch()) {
        return false;
    }

    QString relation = match.captured(1);
    // Obsolete "<" and ">" mean "<=" and ">=" in Debian policy.
    if (relation == QStringLiteral("<")) {
        relation = QStringLiteral("<=");
    } else if (relation == QStringLiteral(">")) {
        relation = QStringLiteral(">=");
    }
    if (op) {
        *op = relation;
    }
    if (version) {
        *version = match.captured(2);
    }
    return true;
}

DebPackageHandler::DependencyMatch DebPackageHandler::matchDependency(const ParsedDependency& dep,
                                                                       const PackageDatabase& db,
                                                                       const VersionPredicate& satisfies)
{
    DependencyMatch result;

    QString op;
    QString required;
    const bool versioned = !dep.versionConstraint.isEmpty();
    // An unparseable constraint is treated as unversioned rather than failing.
    const bool hasConstraint = versioned && splitConstraint(dep.versionConstraint, &op, &required);

    // 1. A real package with that name, which must actually be installed.
    const auto pkgIt = db.packages.constFind(dep.name);
    if (pkgIt != db.packages.constEnd() && pkgIt->installed) {
        result.installedVersion = pkgIt->version;
        if (!hasConstraint || satisfies(pkgIt->version, op, required)) {
            result.satisfied = true;
            return result;
        }
        result.versionMismatch = true;
    }

    // 2. Installed packages that Provide it. Per Debian policy, a versioned
    //    dependency can only be satisfied by a versioned Provides.
    const auto provIt = db.providers.constFind(dep.name);
    if (provIt != db.providers.constEnd()) {
        for (const ProviderRef& provider : *provIt) {
            bool ok = false;
            if (!hasConstraint) {
                ok = true;
            } else if (!provider.providedVersion.isEmpty()) {
                ok = satisfies(provider.providedVersion, op, required);
            }

            if (ok) {
                result.satisfied = true;
                result.versionMismatch = false;
                result.providedBy = provider.packageName;
                result.installedVersion =
                    provider.providedVersion.isEmpty() ? provider.packageVersion : provider.providedVersion;
                return result;
            }

            if (!result.versionMismatch) {
                result.versionMismatch = true;
                result.providedBy = provider.packageName;
                result.installedVersion =
                    provider.providedVersion.isEmpty() ? provider.packageVersion : provider.providedVersion;
            }
        }
    }

    return result;
}

DependencyStatus DebPackageHandler::resolveDependencyGroup(const QString& group, const PackageDatabase& db,
                                                           const VersionPredicate& satisfies)
{
    DependencyStatus status;
    status.raw = group;

    const QList<ParsedDependency> alternatives = splitAlternatives(group);
    if (alternatives.isEmpty()) {
        status.name = group;
        status.versionConstraint = QStringLiteral("(unparsed)");
        status.unparsed = true;
        return status;
    }

    status.name = alternatives.first().name;
    status.versionConstraint = alternatives.first().versionConstraint;

    bool haveMismatch = false;
    for (const ParsedDependency& dep : alternatives) {
        const DependencyMatch match = matchDependency(dep, db, satisfies);
        if (match.satisfied) {
            status.name = dep.name;
            status.versionConstraint = dep.versionConstraint;
            status.installedVersion = match.installedVersion;
            status.providedBy = match.providedBy;
            status.satisfied = true;
            status.versionMismatch = false;
            return status;
        }
        if (match.versionMismatch && !haveMismatch) {
            haveMismatch = true;
            status.name = dep.name;
            status.versionConstraint = dep.versionConstraint;
            status.installedVersion = match.installedVersion;
            status.providedBy = match.providedBy;
            status.versionMismatch = true;
        }
    }

    return status;
}

DebPackageHandler::PackageDatabase DebPackageHandler::loadPackageDatabase(QString* errorMessage) const
{
    // One query for the whole database instead of one per dependency.
    const QStringList args = {QStringLiteral("-W"),
                              QStringLiteral("-f=${Package}\t${db:Status-Abbrev}\t${Version}\t${Provides}\n")};
    CommandResult query = runCommand(QStringLiteral("dpkg-query"), args, 30000);

    // Log a summary rather than thousands of package lines.
    CommandResult logged = query;
    if (!query.startFailed) {
        logged.stdOut = QStringLiteral("(%1 package records read)").arg(query.stdOut.count('\n'));
    }
    recordCommand(QStringLiteral("dpkg-query"), args, logged);

    if (query.startFailed) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to execute dpkg-query: %1").arg(query.stdErr);
        }
        return {};
    }
    if (query.exitCode != 0 && query.stdOut.trimmed().isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("dpkg-query failed: %1").arg(query.stdErr.trimmed());
        }
        return {};
    }

    return parsePackageDatabase(query.stdOut);
}

bool DebPackageHandler::versionSatisfies(const QString& version, const QString& op, const QString& required) const
{
    const QStringList compareArgs = {QStringLiteral("--compare-versions"), version, op, required};
    const CommandResult compare = runCommand(QStringLiteral("dpkg"), compareArgs, 10000);
    recordCommand(QStringLiteral("dpkg"), compareArgs, compare);
    return !compare.startFailed && compare.exitCode == 0;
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
    QString ignoredError;
    if (!errorMessage) {
        errorMessage = &ignoredError;
    }
    errorMessage->clear();

    const QString mergedDepends =
        m_metadata.preDepends.isEmpty() ? m_metadata.depends
                                        : QStringLiteral("%1, %2").arg(m_metadata.preDepends, m_metadata.depends);

    const QList<QString> groups = splitDependencyGroups(mergedDepends);
    if (groups.isEmpty()) {
        return statuses;
    }

    // Snapshot the dpkg database once for this check (fresh after each install/remove).
    const PackageDatabase db = loadPackageDatabase(errorMessage);
    const VersionPredicate satisfies = [this](const QString& version, const QString& op, const QString& required) {
        return versionSatisfies(version, op, required);
    };

    for (const QString& group : groups) {
        statuses.append(resolveDependencyGroup(group, db, satisfies));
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
    const InstallationInfo info = installationInfo(errorMessage);
    if (installedVersion) {
        *installedVersion = info.installed ? info.version : QString();
    }
    return info.installed;
}

InstallationInfo DebPackageHandler::installationInfo(QString* errorMessage) const
{
    if (errorMessage) {
        errorMessage->clear();
    }

    InstallationInfo info;

    if (m_metadata.packageName.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("No package loaded.");
        }
        info.state = InstallationState::Unknown;
        info.stateText = QStringLiteral("No package loaded");
        return info;
    }

    // Query both the Status and Version fields so success is determined by the
    // real dpkg state, not merely by a non-empty version string.
    const QStringList queryArgs = {QStringLiteral("-W"),
                                   QStringLiteral("-f=${Status}\t${Version}\n"),
                                   m_metadata.packageName};
    CommandResult query = runCommand(QStringLiteral("dpkg-query"), queryArgs, 10000);
    recordCommand(QStringLiteral("dpkg-query"), queryArgs, query);

    if (query.startFailed) {
        if (errorMessage) {
            *errorMessage = query.stdErr;
        }
        info.state = InstallationState::Unknown;
        info.stateText = QStringLiteral("Unknown");
        return info;
    }

    // dpkg-query exits non-zero when the package is completely unknown.
    if (query.exitCode != 0) {
        info.state = InstallationState::NotInstalled;
        info.stateText = QStringLiteral("Not installed");
        return info;
    }

    const QString out = query.stdOut.trimmed();
    const int tabIndex = out.indexOf('\t');
    const QString statusField = (tabIndex >= 0 ? out.left(tabIndex) : out).trimmed();
    const QString version = tabIndex >= 0 ? out.mid(tabIndex + 1).trimmed() : QString();

    return classifyStatus(statusField, version);
}

InstallationInfo DebPackageHandler::classifyStatus(const QString& statusField, const QString& version)
{
    InstallationInfo info;
    info.statusField = statusField;
    info.version = version;

    // The Status field has the form "<want> <error> <status>", e.g. "install ok installed".
    const QStringList parts = statusField.split(' ', Qt::SkipEmptyParts);
    const QString currentStatus = parts.isEmpty() ? QString() : parts.last();

    if (statusField == QStringLiteral("install ok installed") && !version.isEmpty()) {
        info.state = InstallationState::Installed;
        info.installed = true;
        info.stateText = QStringLiteral("Installed (%1)").arg(version);
    } else if (currentStatus == QStringLiteral("config-files")) {
        info.state = InstallationState::ConfigFilesRemain;
        info.stateText = QStringLiteral("Not installed (config files remain)");
    } else if (currentStatus == QStringLiteral("not-installed")) {
        info.state = InstallationState::NotInstalled;
        info.stateText = QStringLiteral("Not installed");
    } else if (currentStatus == QStringLiteral("half-installed")
               || currentStatus == QStringLiteral("unpacked")
               || currentStatus == QStringLiteral("half-configured")
               || currentStatus == QStringLiteral("triggers-awaited")
               || currentStatus == QStringLiteral("triggers-pending")) {
        info.state = InstallationState::HalfInstalled;
        info.stateText = QStringLiteral("Not fully installed (%1)").arg(currentStatus);
    } else {
        info.state = InstallationState::NotInstalled;
        info.stateText = statusField.isEmpty()
                             ? QStringLiteral("Not installed")
                             : QStringLiteral("Not installed (%1)").arg(statusField);
    }

    return info;
}

DebPackageHandler::InstallErrorInfo DebPackageHandler::parseInstallError(const QString& output)
{
    InstallErrorInfo info;
    if (output.trimmed().isEmpty()) {
        return info;
    }

    // Detect a file-overwrite conflict, e.g.:
    //   trying to overwrite '/usr/share/applications/x.desktop', which is also in package foo (1.2.3)
    // Handles both the modern form ("... in package foo 1.2.3") and the older
    // parenthesised form ("... in package foo (1.2.3)"). The version is optional.
    static const QRegularExpression overwriteRegex(
        R"(trying to overwrite '([^']+)', which is also in package ([A-Za-z0-9.+:~-]+)(?:\s*\(?([0-9][^)\s]*)\)?)?)");
    const QRegularExpressionMatch match = overwriteRegex.match(output);
    if (match.hasMatch()) {
        info.hasFileConflict = true;
        info.conflictFile = match.captured(1).trimmed();
        info.conflictPackage = match.captured(2).trimmed();
        info.conflictPackageVersion = match.captured(3).trimmed();
    }

    // apt dependency problems ("pkg : Depends: foo but it is not installable").
    static const QRegularExpression unmetDepRegex(
        R"(^\S+\s*:\s*(?:Pre-Depends|Depends|Breaks|Conflicts):)");

    QStringList warningLines;
    const QStringList lines = output.split('\n');
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }

        if (line.contains(QStringLiteral("error processing archive"), Qt::CaseInsensitive)
            || line.contains(QStringLiteral("Errors were encountered"), Qt::CaseInsensitive)) {
            info.archiveError = true;
        }

        if (line.startsWith(QStringLiteral("dpkg:"))
            || line.startsWith(QStringLiteral("E:"))
            || line.contains(QStringLiteral("error processing"), Qt::CaseInsensitive)
            || line.contains(QStringLiteral("trying to overwrite"), Qt::CaseInsensitive)
            || line.contains(QStringLiteral("Errors were encountered"), Qt::CaseInsensitive)
            || line.contains(QStringLiteral("unmet dependencies"), Qt::CaseInsensitive)
            || unmetDepRegex.match(line).hasMatch()) {
            info.relevantLines.append(line);
        } else if (line.startsWith(QStringLiteral("W:"))) {
            warningLines.append(line);
        }
    }

    // Harmless warnings (e.g. apt's unsandboxed _apt download notice) are only
    // shown when nothing more significant was found.
    if (info.relevantLines.isEmpty()) {
        info.relevantLines = warningLines;
    }

    return info;
}

int DebPackageHandler::compareVersions(const QString& a, const QString& b)
{
    if (a == b) {
        return 0;
    }

    const auto test = [&](const char* op) {
        const CommandResult r = runCommand(QStringLiteral("dpkg"),
                                           {QStringLiteral("--compare-versions"), a, QString::fromLatin1(op), b},
                                           10000);
        return !r.startFailed && r.exitCode == 0;
    };

    if (test("eq")) {
        return 0;
    }
    return test("gt") ? 1 : -1;
}

DebPackageHandler::InstallAction DebPackageHandler::actionFromComparison(bool installed, int debVsInstalled)
{
    if (!installed) {
        return InstallAction::Install;
    }
    if (debVsInstalled > 0) {
        return InstallAction::Upgrade;
    }
    if (debVsInstalled == 0) {
        return InstallAction::Reinstall;
    }
    return InstallAction::Downgrade;
}

DebPackageHandler::InstallAction DebPackageHandler::determineInstallAction(const QString& debVersion,
                                                                           const InstallationInfo& info)
{
    if (!info.installed) {
        return InstallAction::Install;
    }
    return actionFromComparison(true, compareVersions(debVersion, info.version));
}

QString DebPackageHandler::actionLabel(InstallAction action)
{
    switch (action) {
    case InstallAction::Upgrade:
        return QStringLiteral("Upgrade");
    case InstallAction::Reinstall:
        return QStringLiteral("Reinstall");
    case InstallAction::Downgrade:
        return QStringLiteral("Downgrade");
    case InstallAction::Install:
        break;
    }
    return QStringLiteral("Install");
}

QString DebPackageHandler::displayCommandLine(const QStringList& argv)
{
    static const QRegularExpression safeRegex(QStringLiteral(R"(^[A-Za-z0-9_@%+=:,./-]+$)"));
    QStringList parts;
    for (const QString& arg : argv) {
        parts.append(safeRegex.match(arg).hasMatch() ? arg : shellQuote(arg));
    }
    return parts.join(' ');
}

QString DebPackageHandler::packageFilePath() const
{
    return m_packageFilePath;
}

QStringList DebPackageHandler::installArguments(InstallAction action, bool allowRemovals) const
{
    if (m_packageFilePath.isEmpty()) {
        return {};
    }

    // apt-get resolves dependencies and installs the local file in one step.
    // The path must be absolute (start with '/') so apt treats it as a file
    // rather than a package name. Whether the package truly ended up installed
    // at the expected version is verified separately in the UI via dpkg-query.
    // -y only answers apt's "Do you want to continue?" prompt: the user has
    // already confirmed the exact changes from the dry run in the GUI, and
    // there is no terminal for apt to ask on.
    QStringList argv = {QStringLiteral("pkexec"),
                        QStringLiteral("env"),
                        QStringLiteral("DEBIAN_FRONTEND=noninteractive"),
                        QStringLiteral("apt-get"),
                        QStringLiteral("install"),
                        QStringLiteral("-y"),
                        QStringLiteral("--allow-downgrades"),
                        QStringLiteral("-o"),
                        QStringLiteral("Dpkg::Options::=--force-confdef"),
                        QStringLiteral("-o"),
                        QStringLiteral("Dpkg::Options::=--force-confold")};
    if (!allowRemovals) {
        argv.append(QStringLiteral("--no-remove"));
    }
    if (action == InstallAction::Reinstall) {
        argv.append(QStringLiteral("--reinstall"));
    }
    argv.append(QFileInfo(m_packageFilePath).absoluteFilePath());
    return argv;
}

QStringList DebPackageHandler::simulateInstallArguments(InstallAction action) const
{
    if (m_packageFilePath.isEmpty()) {
        return {};
    }

    // LC_ALL=C keeps apt's messages parseable; -s needs no root privileges.
    QStringList argv = {QStringLiteral("env"), QStringLiteral("LC_ALL=C"), QStringLiteral("apt-get"),
                        QStringLiteral("install"), QStringLiteral("-s"), QStringLiteral("--allow-downgrades")};
    if (action == InstallAction::Reinstall) {
        argv.append(QStringLiteral("--reinstall"));
    }
    argv.append(QFileInfo(m_packageFilePath).absoluteFilePath());
    return argv;
}

QStringList DebPackageHandler::simulateRemoveArguments() const
{
    if (m_metadata.packageName.isEmpty()) {
        return {};
    }

    return {QStringLiteral("env"), QStringLiteral("LC_ALL=C"), QStringLiteral("apt-get"), QStringLiteral("remove"),
            QStringLiteral("-s"), m_metadata.packageName};
}

DebPackageHandler::SimulationResult DebPackageHandler::simulate(const QStringList& argv) const
{
    if (argv.isEmpty()) {
        SimulationResult empty;
        empty.errorLines.append(QStringLiteral("No package loaded."));
        return empty;
    }

    const CommandResult r = runCommand(argv.first(), argv.mid(1), 60000);
    recordCommand(argv.first(), argv.mid(1), r);
    if (r.startFailed) {
        SimulationResult failed;
        failed.errorLines.append(QStringLiteral("Failed to start %1: %2").arg(argv.first(), r.stdErr.trimmed()));
        return failed;
    }
    return parseSimulation(r.stdOut + QStringLiteral("\n") + r.stdErr, r.exitCode);
}

DebPackageHandler::SimulationResult DebPackageHandler::parseSimulation(const QString& output, int exitCode)
{
    // Examples:
    //   Inst foo (1.0 local-deb [amd64])            new install
    //   Inst foo [0.9] (1.0 Debian:testing [amd64]) upgrade/downgrade/reinstall
    //   Remv bar [2.1]                               removal
    static const QRegularExpression instRegex(QStringLiteral(R"(^Inst (\S+)(?: \[([^\]]*)\])?(?: \((\S+))?)"));
    static const QRegularExpression remvRegex(QStringLiteral(R"(^Remv (\S+)(?: \[([^\]]*)\])?)"));

    SimulationResult result;
    bool inProblemBlock = false;
    const QStringList lines = output.split('\n');
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            inProblemBlock = false;
            continue;
        }

        QRegularExpressionMatch m = instRegex.match(line);
        if (m.hasMatch()) {
            result.installs.append({m.captured(1), m.captured(2), m.captured(3)});
            continue;
        }
        m = remvRegex.match(line);
        if (m.hasMatch()) {
            result.removals.append({m.captured(1), m.captured(2), QString()});
            continue;
        }

        // apt explains unsatisfiable dependencies in an indented block after
        // this header, followed by "E:" lines.
        if (line.startsWith(QStringLiteral("The following packages have unmet dependencies"))) {
            inProblemBlock = true;
            result.errorLines.append(line);
        } else if (line.startsWith(QStringLiteral("E:"))) {
            inProblemBlock = false;
            result.errorLines.append(line);
        } else if (inProblemBlock && rawLine.startsWith(' ')) {
            result.errorLines.append(line);
        }
    }

    result.ok = (exitCode == 0) && result.errorLines.indexOf(QRegularExpression(QStringLiteral("^E:"))) < 0;
    if (!result.ok && result.errorLines.isEmpty()) {
        result.errorLines.append(QStringLiteral("apt-get exited with code %1.").arg(exitCode));
    }
    return result;
}

QStringList DebPackageHandler::removeArguments() const
{
    if (m_metadata.packageName.isEmpty()) {
        return {};
    }

    return {QStringLiteral("pkexec"), QStringLiteral("apt-get"), QStringLiteral("remove"), QStringLiteral("-y"),
            m_metadata.packageName};
}

QString DebPackageHandler::installCommand() const
{
    return displayCommandLine(installArguments(InstallAction::Install));
}

QString DebPackageHandler::removeCommand() const
{
    return displayCommandLine(removeArguments());
}
