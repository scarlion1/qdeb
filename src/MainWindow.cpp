#include "MainWindow.h"

#include <QApplication>
#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextCursor>
#include <QTextEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(const QString& startupPackagePath, QWidget* parent)
    : QMainWindow(parent)
{
    createUi();
    connectSignals();
    clearPackageView();
    statusBar()->showMessage(QStringLiteral("Ready"));

    if (!startupPackagePath.trimmed().isEmpty()) {
        m_packagePathEdit->setText(startupPackagePath);
        QTimer::singleShot(0, this, &MainWindow::onLoadPackage);
    }
}

void MainWindow::createUi()
{
    setWindowTitle(QStringLiteral("QDeb %1 - KDE Package Installer").arg(QCoreApplication::applicationVersion()));
    resize(920, 640);

    // The main content and the terminal live in a vertical splitter so the
    // terminal can be resized by dragging the handle below the toggle button.
    QWidget* central = new QWidget(this);
    QVBoxLayout* centralLayout = new QVBoxLayout(central);
    m_splitter = new QSplitter(Qt::Vertical, central);
    m_splitter->setChildrenCollapsible(false);
    centralLayout->addWidget(m_splitter);

    QWidget* content = new QWidget(m_splitter);
    QVBoxLayout* rootLayout = new QVBoxLayout(content);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    QHBoxLayout* fileRow = new QHBoxLayout();
    m_packagePathEdit = new QLineEdit(this);
    m_packagePathEdit->setPlaceholderText(QStringLiteral("Select a .deb file to inspect"));
    m_browseButton = new QPushButton(QStringLiteral("Browse..."), this);

    fileRow->addWidget(new QLabel(QStringLiteral("Package:"), this));
    fileRow->addWidget(m_packagePathEdit, 1);
    fileRow->addWidget(m_browseButton);

    rootLayout->addLayout(fileRow);

    QTabWidget* tabs = new QTabWidget(this);

    QWidget* infoTab = new QWidget(this);
    QVBoxLayout* infoLayout = new QVBoxLayout(infoTab);
    QFormLayout* form = new QFormLayout();

    m_nameValue = new QLabel(this);
    m_versionValue = new QLabel(this);
    m_archValue = new QLabel(this);
    m_maintainerValue = new QLabel(this);
    m_sizeValue = new QLabel(this);
    m_sectionValue = new QLabel(this);
    m_priorityValue = new QLabel(this);
    m_homepageValue = new QLabel(this);
    m_stateValue = new QLabel(this);

    const QList<QLabel*> metadataLabels = {
        m_nameValue,
        m_versionValue,
        m_archValue,
        m_maintainerValue,
        m_sizeValue,
        m_sectionValue,
        m_priorityValue,
        m_homepageValue,
        m_stateValue,
    };

    for (QLabel* label : metadataLabels) {
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
    }

    // Field names are the only bold text in the window.
    const auto addField = [this, form](const QString& text, QLabel* value) {
        auto* label = new QLabel(text, this);
        QFont boldFont = label->font();
        boldFont.setBold(true);
        label->setFont(boldFont);
        form->addRow(label, value);
    };

    addField(QStringLiteral("Name:"), m_nameValue);
    addField(QStringLiteral("Version:"), m_versionValue);
    addField(QStringLiteral("Architecture:"), m_archValue);
    addField(QStringLiteral("Maintainer:"), m_maintainerValue);
    addField(QStringLiteral("Installed Size (KiB):"), m_sizeValue);
    addField(QStringLiteral("Section:"), m_sectionValue);
    addField(QStringLiteral("Priority:"), m_priorityValue);
    addField(QStringLiteral("Homepage:"), m_homepageValue);
    addField(QStringLiteral("Current State:"), m_stateValue);

    infoLayout->addLayout(form);

    m_descriptionValue = new QPlainTextEdit(this);
    m_descriptionValue->setReadOnly(true);
    infoLayout->addWidget(new QLabel(QStringLiteral("Description:"), this));
    infoLayout->addWidget(m_descriptionValue, 1);

    QWidget* depsTab = new QWidget(this);
    QVBoxLayout* depsLayout = new QVBoxLayout(depsTab);
    m_dependenciesTable = new QTableWidget(this);
    m_dependenciesTable->setColumnCount(4);
    m_dependenciesTable->setHorizontalHeaderLabels(
        {QStringLiteral("Dependency"), QStringLiteral("Constraint"), QStringLiteral("Installed Version"), QStringLiteral("Status")});
    m_dependenciesTable->horizontalHeader()->setStretchLastSection(true);
    m_dependenciesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_dependenciesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_dependenciesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_dependenciesTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_dependenciesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    depsLayout->addWidget(m_dependenciesTable);

    QWidget* filesTab = new QWidget(this);
    QVBoxLayout* filesLayout = new QVBoxLayout(filesTab);
    m_filesTree = new QTreeWidget(this);
    m_filesTree->setHeaderLabels({QStringLiteral("Path")});
    filesLayout->addWidget(m_filesTree);

    // Scrollable so the terminal splitter can shrink the content area freely.
    auto* infoScroll = new QScrollArea(this);
    infoScroll->setWidgetResizable(true);
    infoScroll->setFrameShape(QFrame::NoFrame);
    infoScroll->setWidget(infoTab);
    m_descriptionValue->setMinimumHeight(60);

    tabs->addTab(infoScroll, QStringLiteral("Package Information"));
    tabs->addTab(depsTab, QStringLiteral("Dependencies"));
    tabs->addTab(filesTab, QStringLiteral("Included Files"));

    rootLayout->addWidget(tabs, 1);

    QHBoxLayout* actionsLayout = new QHBoxLayout();
    m_installButton = new QPushButton(QStringLiteral("Install"), this);
    m_removeButton = new QPushButton(QStringLiteral("Remove"), this);
    m_progressBar = new QProgressBar(this);
    m_progressBar->setVisible(false);
    m_progressBar->setRange(0, 0);
    m_progressBar->setMaximumWidth(280);

    actionsLayout->addWidget(m_installButton);
    actionsLayout->addWidget(m_removeButton);
    actionsLayout->addStretch();
    actionsLayout->addWidget(m_progressBar);

    rootLayout->addLayout(actionsLayout);

    m_terminalToggleButton = new QPushButton(QStringLiteral("Show Terminal Output"), this);
    m_terminalToggleButton->setCheckable(true);
    m_terminalToggleButton->setChecked(false);
    rootLayout->addWidget(m_terminalToggleButton);

    m_terminalOutput = new QTextEdit(m_splitter);
    m_terminalOutput->setReadOnly(true);
    m_terminalOutput->setVisible(false);
    m_terminalOutput->setMinimumHeight(60);
    m_terminalOutput->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_terminalOutput->setStyleSheet(QStringLiteral("background-color: #1e1e1e; color: #d4d4d4;"));

    m_splitter->addWidget(content);
    m_splitter->addWidget(m_terminalOutput);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 0);

    // Remember the terminal height across runs.
    m_terminalHeight = QSettings().value(QStringLiteral("ui/terminalHeight"), 200).toInt();
    connect(m_splitter, &QSplitter::splitterMoved, this, [this]() {
        if (m_terminalOutput->isVisible()) {
            m_terminalHeight = m_splitter->sizes().value(1, m_terminalHeight);
            QSettings().setValue(QStringLiteral("ui/terminalHeight"), m_terminalHeight);
        }
    });

    setCentralWidget(central);
}

void MainWindow::connectSignals()
{
    connect(m_browseButton, &QPushButton::clicked, this, &MainWindow::onBrowsePackage);
    connect(m_packagePathEdit, &QLineEdit::returnPressed, this, &MainWindow::onLoadPackage);
    connect(m_installButton, &QPushButton::clicked, this, &MainWindow::onInstallClicked);
    connect(m_removeButton, &QPushButton::clicked, this, &MainWindow::onRemoveClicked);
    connect(m_terminalToggleButton, &QPushButton::toggled, this, &MainWindow::onTerminalToggled);
}

void MainWindow::clearPackageView()
{
    const QString empty = QStringLiteral("-");

    m_nameValue->setText(empty);
    m_versionValue->setText(empty);
    m_archValue->setText(empty);
    m_maintainerValue->setText(empty);
    m_sizeValue->setText(empty);
    m_sectionValue->setText(empty);
    m_priorityValue->setText(empty);
    m_homepageValue->setText(empty);
    m_stateValue->setText(QStringLiteral("No package loaded"));
    m_descriptionValue->clear();

    m_dependenciesTable->clearContents();
    m_dependenciesTable->setRowCount(0);
    m_filesTree->clear();

    m_packageInstalled = false;
    m_installedVersion.clear();
    m_installAction = DebPackageHandler::InstallAction::Install;
    updateActionButtons(false);
}

bool MainWindow::loadPackageFromPath(const QString& packagePath, bool showErrors)
{
    const QFileInfo packageInfo(packagePath);
    if (!packageInfo.exists() || !packageInfo.isFile()) {
        const QString error = QStringLiteral("The specified file does not exist: %1").arg(packagePath);
        clearPackageView();
        statusBar()->showMessage(QStringLiteral("Load failed"), 6000);
        if (showErrors) {
            QMessageBox::critical(this, QStringLiteral("Failed to load package"), error);
        }
        return false;
    }

    if (!packageInfo.isReadable()) {
        const QString error = QStringLiteral("The specified file is not readable: %1").arg(packagePath);
        clearPackageView();
        statusBar()->showMessage(QStringLiteral("Load failed"), 6000);
        if (showErrors) {
            QMessageBox::critical(this, QStringLiteral("Failed to load package"), error);
        }
        return false;
    }

    if (packageInfo.suffix().compare(QStringLiteral("deb"), Qt::CaseInsensitive) != 0) {
        const QString error = QStringLiteral("The selected file is not a .deb package: %1").arg(packagePath);
        clearPackageView();
        statusBar()->showMessage(QStringLiteral("Load failed"), 6000);
        if (showErrors) {
            QMessageBox::warning(this, QStringLiteral("Invalid package file"), error);
        }
        return false;
    }

    QString error;
    if (!m_handler.loadPackage(packageInfo.absoluteFilePath(), &error)) {
        appendTerminalOutput(m_handler.takeCommandOutput());
        clearPackageView();
        statusBar()->showMessage(QStringLiteral("Load failed"), 6000);
        if (showErrors) {
            QMessageBox::critical(this, QStringLiteral("Failed to load package"), error);
        }
        return false;
    }

    m_packagePathEdit->setText(packageInfo.absoluteFilePath());
    appendTerminalOutput(m_handler.takeCommandOutput());
    refreshView();
    return true;
}

void MainWindow::refreshView()
{
    const PackageMetadata meta = m_handler.metadata();

    m_nameValue->setText(meta.packageName);
    m_versionValue->setText(meta.version);
    m_archValue->setText(meta.architecture);
    m_maintainerValue->setText(meta.maintainer);
    m_sizeValue->setText(meta.installedSize);
    m_sectionValue->setText(meta.section);
    m_priorityValue->setText(meta.priority);
    m_homepageValue->setText(meta.homepage);
    m_descriptionValue->setPlainText(meta.description);

    QString depError;
    const QList<DependencyStatus> deps = m_handler.checkDependencies(&depError);
    m_dependenciesTable->setRowCount(deps.size());

    int unsatisfiedCount = 0;
    for (int i = 0; i < deps.size(); ++i) {
        const DependencyStatus& dep = deps.at(i);

        auto* depName = new QTableWidgetItem(dep.name.isEmpty() ? dep.raw : dep.name);
        auto* depConstraint = new QTableWidgetItem(dep.versionConstraint);
        auto* depInstalled = new QTableWidgetItem(dep.installedVersion.isEmpty() ? QStringLiteral("-") : dep.installedVersion);
        QString statusText;
        if (dep.satisfied) {
            statusText = dep.providedBy.isEmpty()
                             ? QStringLiteral("✅ Satisfied")
                             : QStringLiteral("✅ Satisfied (provided by %1)").arg(dep.providedBy);
        } else if (dep.unparsed) {
            statusText = QStringLiteral("⚠ Could not parse");
        } else if (dep.versionMismatch) {
            statusText = dep.providedBy.isEmpty()
                             ? QStringLiteral("⚠ Version mismatch")
                             : QStringLiteral("⚠ Version mismatch (provided by %1)").arg(dep.providedBy);
        } else {
            statusText = QStringLiteral("❌ Missing");
        }
        auto* depStatus = new QTableWidgetItem(statusText);

        if (!dep.satisfied) {
            ++unsatisfiedCount;
        }

        m_dependenciesTable->setItem(i, 0, depName);
        m_dependenciesTable->setItem(i, 1, depConstraint);
        m_dependenciesTable->setItem(i, 2, depInstalled);
        m_dependenciesTable->setItem(i, 3, depStatus);
    }

    QString filesError;
    const QStringList files = m_handler.listFiles(&filesError);
    m_filesTree->clear();

    for (const QString& filePath : files) {
        auto* item = new QTreeWidgetItem({filePath});
        m_filesTree->addTopLevelItem(item);
    }

    QString installErr;
    const InstallationInfo installInfo = m_handler.installationInfo(&installErr);
    const bool installed = installInfo.installed;
    m_packageInstalled = installed;
    m_installedVersion = installed ? installInfo.version : QString();
    m_installAction = DebPackageHandler::determineInstallAction(meta.version, installInfo);
    m_stateValue->setText(installInfo.stateText);

    appendTerminalOutput(m_handler.takeCommandOutput());

    updateActionButtons(installed);

    if (!depError.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("Dependency check warning: %1").arg(depError), 6000);
    } else if (!filesError.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("File list warning: %1").arg(filesError), 6000);
    } else if (!installErr.isEmpty() && installed) {
        statusBar()->showMessage(QStringLiteral("Install status warning: %1").arg(installErr), 6000);
    } else {
        statusBar()->showMessage(
            QStringLiteral("Loaded %1 dependencies (%2 unsatisfied), %3 files")
                .arg(deps.size())
                .arg(unsatisfiedCount)
                .arg(files.size()),
            8000);
    }
}

void MainWindow::updateActionButtons(bool isInstalled)
{
    const bool packageLoaded = !m_handler.metadata().packageName.isEmpty();
    const bool busy = m_currentOperation != OperationType::None;

    // Installed packages can still be upgraded, reinstalled or downgraded.
    m_installButton->setText(DebPackageHandler::actionLabel(m_installAction));
    m_installButton->setEnabled(packageLoaded && !busy);
    m_removeButton->setEnabled(packageLoaded && isInstalled && !busy);
    m_browseButton->setEnabled(!busy);
}

void MainWindow::setBusy(bool busy, const QString& message)
{
    if (busy) {
        m_progressBar->setVisible(true);
        statusBar()->showMessage(message.isEmpty() ? QStringLiteral("Working...") : message);
    } else {
        m_progressBar->setVisible(false);
        if (!message.isEmpty()) {
            statusBar()->showMessage(message, 6000);
        }
    }

    updateActionButtons(m_packageInstalled);
}

void MainWindow::presentFailureDialog(OperationType type, const QString& action, int exitCode,
                                      const QString& stdOut, const QString& stdErr)
{
    const QString title = QStringLiteral("%1 failed").arg(action);
    QString message;

    // pkexec returns 126 when authorization fails or the prompt is dismissed,
    // and 127 when the helper cannot be executed. In both cases the actual
    // operation never ran.
    if (exitCode == 126 || exitCode == 127) {
        message = QStringLiteral(
                      "Authentication was cancelled or failed, so the operation did not run.\n\n"
                      "Administrator privileges are required to %1 packages. Please try again "
                      "and confirm the authentication prompt.")
                      .arg(type == OperationType::Remove ? QStringLiteral("remove") : action.toLower());
        QMessageBox::critical(this, title, message);
        return;
    }

    // apt-get writes most errors to stdout; stderr often only holds W: warnings.
    const DebPackageHandler::InstallErrorInfo err =
        DebPackageHandler::parseInstallError(stdOut + QStringLiteral("\n") + stdErr);

    if (err.hasFileConflict) {
        const QString packageWithVersion =
            err.conflictPackageVersion.isEmpty()
                ? err.conflictPackage
                : QStringLiteral("%1 (%2)").arg(err.conflictPackage, err.conflictPackageVersion);
        message = QStringLiteral(
                      "The package could not be installed because it tries to overwrite a file "
                      "that is already owned by another package.\n\n"
                      "Conflicting file:\n  %1\n\n"
                      "Already provided by package:\n  %2\n\n"
                      "You can remove the package '%3' first and then retry the installation.")
                      .arg(err.conflictFile, packageWithVersion, err.conflictPackage);
    } else if (!err.relevantLines.isEmpty()) {
        message = QStringLiteral("%1 failed with exit code %2.\n\nDetails:\n%3")
                      .arg(action)
                      .arg(exitCode)
                      .arg(err.relevantLines.join(QStringLiteral("\n")));
    } else {
        QString detail = stdErr.trimmed();
        if (detail.isEmpty()) {
            detail = stdOut.trimmed();
        }
        if (detail.isEmpty()) {
            detail = QStringLiteral("No additional output was produced.");
        }
        message = QStringLiteral("%1 failed with exit code %2.\n\n%3").arg(action).arg(exitCode).arg(detail);
    }

    QMessageBox::critical(this, title, message);
}

void MainWindow::appendTerminalOutput(const QString& text)
{
    if (!m_terminalOutput || text.trimmed().isEmpty()) {
        return;
    }

    m_terminalOutput->moveCursor(QTextCursor::End);
    if (!m_terminalOutput->toPlainText().isEmpty()) {
        m_terminalOutput->insertPlainText(QStringLiteral("\n"));
    }
    m_terminalOutput->insertPlainText(text.trimmed());
    m_terminalOutput->moveCursor(QTextCursor::End);
}

void MainWindow::setTerminalVisible(bool visible)
{
    if (!visible && m_terminalOutput->isVisible()) {
        m_terminalHeight = m_splitter->sizes().value(1, m_terminalHeight);
    }

    m_terminalOutput->setVisible(visible);

    if (visible) {
        // Restore the previous terminal height.
        const int total = m_splitter->height() - m_splitter->handleWidth();
        const int terminal = qBound(m_terminalOutput->minimumHeight(), m_terminalHeight, qMax(60, total - 200));
        m_splitter->setSizes({qMax(0, total - terminal), terminal});
    }
    m_terminalToggleButton->setText(visible ? QStringLiteral("Hide Terminal Output") : QStringLiteral("Show Terminal Output"));
}

void MainWindow::onTerminalToggled(bool visible)
{
    setTerminalVisible(visible);
}

bool MainWindow::ensurePackageLoaded()
{
    if (!m_handler.metadata().packageName.isEmpty()) {
        return true;
    }

    QMessageBox::warning(this, QStringLiteral("No package loaded"), QStringLiteral("Please load a .deb file first."));
    return false;
}

void MainWindow::startPrivilegedOperation(OperationType type, const QStringList& argv)
{
    if (argv.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Invalid operation"), QStringLiteral("No valid backend command is available."));
        return;
    }

    if (m_operationProcess) {
        m_operationProcess->deleteLater();
        m_operationProcess = nullptr;
    }

    m_currentOperation = type;
    m_operationStdOutBuffer.clear();
    m_operationStdErrBuffer.clear();
    m_operationProcess = new QProcess(this);

    connect(m_operationProcess, &QProcess::started, this, &MainWindow::onOperationStarted);
    connect(m_operationProcess, &QProcess::readyReadStandardOutput, this, &MainWindow::onOperationStdOutReady);
    connect(m_operationProcess, &QProcess::readyReadStandardError, this, &MainWindow::onOperationStdErrReady);
    connect(m_operationProcess,
            qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this,
            [this](int exitCode, QProcess::ExitStatus) { onOperationFinished(exitCode); });
    // Without a shell wrapper, a missing program never emits finished(); report it instead.
    connect(m_operationProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_operationProcess) {
            m_operationStdErrBuffer.append(
                QStringLiteral("E: Failed to start command: %1\n").arg(m_operationProcess->errorString()));
            appendTerminalOutput(QStringLiteral("[error] Failed to start command: %1").arg(m_operationProcess->errorString()));
            onOperationFinished(-1);
        }
    });

    appendTerminalOutput(QStringLiteral("[%1] $ %2")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss")),
                                  DebPackageHandler::displayCommandLine(argv)));
    // Arguments go straight to the process (no shell), so paths need no quoting.
    m_operationProcess->start(argv.first(), argv.mid(1));
}

void MainWindow::onBrowsePackage()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this, QStringLiteral("Select Debian Package"), QString(), QStringLiteral("Debian Package (*.deb)"));

    if (filePath.isEmpty()) {
        return;
    }

    m_packagePathEdit->setText(filePath);
    onLoadPackage();
}

void MainWindow::onLoadPackage()
{
    const QString packagePath = m_packagePathEdit->text().trimmed();
    if (packagePath.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Input required"), QStringLiteral("Please select a .deb package file."));
        return;
    }

    loadPackageFromPath(packagePath);
}

void MainWindow::onInstallClicked()
{
    if (!ensurePackageLoaded()) {
        return;
    }

    const DebPackageHandler::InstallAction action = m_installAction;
    const QString label = DebPackageHandler::actionLabel(action);
    const PackageMetadata meta = m_handler.metadata();
    const QString versionInfo = (action == DebPackageHandler::InstallAction::Install)
                                    ? QStringLiteral(" (%1)").arg(meta.version)
                                    : QStringLiteral(" (installed %1, package %2)").arg(m_installedVersion, meta.version);

    DebPackageHandler::SimulationResult plan;
    if (!confirmPlannedChanges(QStringLiteral("%1 package").arg(label),
                               QStringLiteral("%1 package '%2'%3?").arg(label, meta.packageName, versionInfo),
                               m_handler.simulateInstallArguments(action), &plan)) {
        return;
    }

    // Only allow apt to remove packages if the user just approved those removals.
    m_runningInstallAction = action;
    startPrivilegedOperation(OperationType::Install, m_handler.installArguments(action, !plan.removals.isEmpty()));
}

bool MainWindow::confirmPlannedChanges(const QString& title, const QString& question, const QStringList& simulateArgv,
                                       DebPackageHandler::SimulationResult* plan)
{
    setBusy(true, QStringLiteral("Checking what will change..."));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    *plan = m_handler.simulate(simulateArgv);
    QApplication::restoreOverrideCursor();
    appendTerminalOutput(m_handler.takeCommandOutput());
    setBusy(false, QString());
    statusBar()->clearMessage();

    if (!plan->ok) {
        QMessageBox::critical(this,
                              QStringLiteral("%1: cannot continue").arg(title),
                              QStringLiteral("apt reports that this cannot be done, so nothing was changed.\n\n%1")
                                  .arg(plan->errorLines.join(QStringLiteral("\n"))));
        return false;
    }

    auto describe = [](const DebPackageHandler::PlannedChange& c) {
        if (c.oldVersion.isEmpty() || c.newVersion.isEmpty()) {
            return QStringLiteral("  %1 %2").arg(c.package, c.oldVersion + c.newVersion);
        }
        return QStringLiteral("  %1 %2 → %3").arg(c.package, c.oldVersion, c.newVersion);
    };

    QStringList sections;
    if (!plan->installs.isEmpty()) {
        QStringList items;
        for (const auto& c : plan->installs) {
            items.append(describe(c));
        }
        sections.append(QStringLiteral("Packages to install or change (%1):\n%2")
                            .arg(plan->installs.size())
                            .arg(items.join(QStringLiteral("\n"))));
    }
    if (!plan->removals.isEmpty()) {
        QStringList items;
        for (const auto& c : plan->removals) {
            items.append(describe(c));
        }
        sections.append(QStringLiteral("⚠ Packages that will be REMOVED (%1):\n%2")
                            .arg(plan->removals.size())
                            .arg(items.join(QStringLiteral("\n"))));
    }

    QMessageBox box(this);
    box.setWindowTitle(title);
    box.setIcon(plan->removals.isEmpty() ? QMessageBox::Question : QMessageBox::Warning);
    box.setText(question);
    box.setInformativeText(sections.join(QStringLiteral("\n\n")) +
                           QStringLiteral("\n\nAdministrator privileges are required."));
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    // A removal is never the default answer.
    box.setDefaultButton(plan->removals.isEmpty() ? QMessageBox::Yes : QMessageBox::No);
    return box.exec() == QMessageBox::Yes;
}

void MainWindow::onRemoveClicked()
{
    if (!ensurePackageLoaded()) {
        return;
    }

    DebPackageHandler::SimulationResult plan;
    if (!confirmPlannedChanges(QStringLiteral("Remove package"),
                               QStringLiteral("Remove package '%1'?").arg(m_handler.metadata().packageName),
                               m_handler.simulateRemoveArguments(), &plan)) {
        return;
    }

    startPrivilegedOperation(OperationType::Remove, m_handler.removeArguments());
}

void MainWindow::onOperationStarted()
{
    QString action = QStringLiteral("Removing...");
    if (m_currentOperation == OperationType::Install) {
        switch (m_runningInstallAction) {
        case DebPackageHandler::InstallAction::Upgrade:
            action = QStringLiteral("Upgrading...");
            break;
        case DebPackageHandler::InstallAction::Reinstall:
            action = QStringLiteral("Reinstalling...");
            break;
        case DebPackageHandler::InstallAction::Downgrade:
            action = QStringLiteral("Downgrading...");
            break;
        case DebPackageHandler::InstallAction::Install:
            action = QStringLiteral("Installing...");
            break;
        }
    }
    setBusy(true, action);
}

void MainWindow::onOperationStdOutReady()
{
    if (!m_operationProcess) {
        return;
    }

    const QString chunk = QString::fromLocal8Bit(m_operationProcess->readAllStandardOutput());
    if (chunk.isEmpty()) {
        return;
    }

    m_operationStdOutBuffer.append(chunk);
    appendTerminalOutput(QStringLiteral("[stdout]\n%1").arg(chunk.trimmed()));
}

void MainWindow::onOperationStdErrReady()
{
    if (!m_operationProcess) {
        return;
    }

    const QString chunk = QString::fromLocal8Bit(m_operationProcess->readAllStandardError());
    if (chunk.isEmpty()) {
        return;
    }

    m_operationStdErrBuffer.append(chunk);
    appendTerminalOutput(QStringLiteral("[stderr]\n%1").arg(chunk.trimmed()));
}

void MainWindow::onOperationFinished(int exitCode)
{
    if (m_operationProcess) {
        m_operationStdOutBuffer.append(QString::fromLocal8Bit(m_operationProcess->readAllStandardOutput()));
        m_operationStdErrBuffer.append(QString::fromLocal8Bit(m_operationProcess->readAllStandardError()));
    }

    const QString stdOut = m_operationStdOutBuffer;
    const QString stdErr = m_operationStdErrBuffer;

    const OperationType operation = m_currentOperation;

    QString actionVerb;
    if (operation == OperationType::Install) {
        actionVerb = DebPackageHandler::actionLabel(m_runningInstallAction);
    } else if (operation == OperationType::Remove) {
        actionVerb = QStringLiteral("Remove");
    } else {
        actionVerb = QStringLiteral("Operation");
    }

    appendTerminalOutput(QStringLiteral("[exit] %1").arg(exitCode));

    // Clear the operation state and tear down the process before re-querying so
    // that refreshView() re-enables the buttons and reflects the real state.
    m_currentOperation = OperationType::None;
    if (m_operationProcess) {
        m_operationProcess->deleteLater();
        m_operationProcess = nullptr;
    }

    // Re-verify the actual installation state from dpkg rather than trusting the
    // exit code alone.
    refreshView();
    const bool installedNow = m_packageInstalled;
    const QString expectedVersion = m_handler.metadata().version;
    // After any install/upgrade/reinstall/downgrade the installed version must
    // match the .deb; an old version left in place is a failure. The exit code
    // is also required, since a failed reinstall leaves the same version behind.
    const bool versionMatches =
        installedNow && DebPackageHandler::compareVersions(m_installedVersion, expectedVersion) == 0;

    bool success = false;
    if (operation == OperationType::Install) {
        success = versionMatches && exitCode == 0;
    } else if (operation == OperationType::Remove) {
        success = !installedNow;
    } else {
        success = (exitCode == 0);
    }

    // Authentication problems mean the operation never actually ran.
    const bool authFailure = (exitCode == 126 || exitCode == 127);

    if (success && !authFailure) {
        appendTerminalOutput(QStringLiteral("[result] %1 succeeded").arg(actionVerb));
        setBusy(false, QStringLiteral("%1 succeeded").arg(actionVerb));
    } else {
        QString reason;
        if (authFailure) {
            reason = QStringLiteral("authentication cancelled or failed");
        } else if (operation == OperationType::Install && !installedNow) {
            reason = QStringLiteral("package is not installed after the operation");
        } else if (operation == OperationType::Install && !versionMatches) {
            reason = QStringLiteral("installed version is %1, expected %2").arg(m_installedVersion, expectedVersion);
        } else if (operation == OperationType::Install) {
            reason = QStringLiteral("exit code %1").arg(exitCode);
        } else if (operation == OperationType::Remove) {
            reason = QStringLiteral("package is still installed after the operation");
        } else {
            reason = QStringLiteral("exit code %1").arg(exitCode);
        }

        appendTerminalOutput(QStringLiteral("[result] %1 FAILED: %2").arg(actionVerb, reason));
        setBusy(false, QStringLiteral("%1 failed").arg(actionVerb));
        presentFailureDialog(operation, actionVerb, exitCode, stdOut, stdErr);
    }

    m_operationStdOutBuffer.clear();
    m_operationStdErrBuffer.clear();
}
