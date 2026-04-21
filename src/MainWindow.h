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

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void onBrowsePackage();
    void onLoadPackage();
    void onInstallClicked();
    void onRemoveClicked();

    void onOperationStarted();
    void onOperationFinished(int exitCode);

private:
    enum class OperationType {
        None,
        Install,
        Remove
    };

    void createUi();
    void connectSignals();
    void clearPackageView();
    void refreshView();
    void updateActionButtons(bool isInstalled);
    void setBusy(bool busy, const QString& message = {});
    void showCommandFailure(const QString& action, int exitCode, const QString& stdOut, const QString& stdErr);

    bool ensurePackageLoaded();
    void startPrivilegedOperation(OperationType type, const QString& commandLine);

    DebPackageHandler m_handler;
    QString m_installedVersion;

    QLineEdit* m_packagePathEdit = nullptr;
    QPushButton* m_browseButton = nullptr;
    QPushButton* m_loadButton = nullptr;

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
    QProcess* m_operationProcess = nullptr;
    OperationType m_currentOperation = OperationType::None;
};
