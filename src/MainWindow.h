#pragma once

#include "debpackagehandler.h"

#include <QMainWindow>

class QLineEdit;
class QLabel;
class QPushButton;
class QPlainTextEdit;
class QTableWidget;
class QTreeWidget;
class QProgressBar;
class QProcess;
class QSplitter;
class QTextEdit;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const QString& startupPackagePath = QString(), QWidget* parent = nullptr);

private slots:
    void onBrowsePackage();
    void onLoadPackage();
    void onInstallClicked();
    void onRemoveClicked();

    void onOperationStarted();
    void onOperationStdOutReady();
    void onOperationStdErrReady();
    void onOperationFinished(int exitCode);
    void onTerminalToggled(bool visible);

private:
    enum class OperationType {
        None,
        Install,
        Remove
    };

    void createUi();
    void connectSignals();
    void clearPackageView();
    bool loadPackageFromPath(const QString& packagePath, bool showErrors = true);
    void refreshView();
    void updateActionButtons(bool isInstalled);
    void setBusy(bool busy, const QString& message = {});
    void presentFailureDialog(OperationType type, const QString& action, int exitCode,
                              const QString& stdOut, const QString& stdErr);
    void appendTerminalOutput(const QString& text);
    void setTerminalVisible(bool visible);

    bool ensurePackageLoaded();
    // Dry-runs the operation and asks the user to approve the exact changes.
    // Returns false if the dry run failed or the user declined.
    bool confirmPlannedChanges(const QString& title, const QString& question, const QStringList& simulateArgv,
                               DebPackageHandler::SimulationResult* plan);
    void startPrivilegedOperation(OperationType type, const QStringList& argv);

    DebPackageHandler m_handler;
    QString m_installedVersion;
    bool m_packageInstalled = false;
    // Action offered by the Install button (Install/Upgrade/Reinstall/Downgrade),
    // and the one captured when the running operation was started.
    DebPackageHandler::InstallAction m_installAction = DebPackageHandler::InstallAction::Install;
    DebPackageHandler::InstallAction m_runningInstallAction = DebPackageHandler::InstallAction::Install;

    QLineEdit* m_packagePathEdit = nullptr;
    QPushButton* m_browseButton = nullptr;

    QLabel* m_nameValue = nullptr;
    QLabel* m_versionValue = nullptr;
    QLabel* m_archValue = nullptr;
    QLabel* m_maintainerValue = nullptr;
    QLabel* m_sizeValue = nullptr;
    QLabel* m_sectionValue = nullptr;
    QLabel* m_priorityValue = nullptr;
    QLabel* m_homepageValue = nullptr;
    QLabel* m_stateValue = nullptr;
    QPlainTextEdit* m_descriptionValue = nullptr;

    QTableWidget* m_dependenciesTable = nullptr;
    QTreeWidget* m_filesTree = nullptr;

    QPushButton* m_installButton = nullptr;
    QPushButton* m_removeButton = nullptr;

    QProgressBar* m_progressBar = nullptr;

    QPushButton* m_terminalToggleButton = nullptr;
    QTextEdit* m_terminalOutput = nullptr;
    QSplitter* m_splitter = nullptr;
    int m_terminalHeight = 200; // Last visible terminal height, restored when shown again.

    QProcess* m_operationProcess = nullptr;
    QString m_operationStdOutBuffer;
    QString m_operationStdErrBuffer;
    OperationType m_currentOperation = OperationType::None;
};
