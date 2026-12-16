#pragma once

#include <QFile>
#include <QLabel>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>

#include "core/certhelpers.h"
#include "core/config.h"
#include "core/servermanager.h"

class QAction;
class QCheckBox;
class QLineEdit;
class QMenu;
class QSpinBox;

// 主界面：左侧栏导航（状态/日志/配置）+ 居中状态页 + 双主题。
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *obj, QEvent *ev) override;

private slots:
    void onLog(const QString &line);
    void onStateChanged(ServerManager::State state);
    void onTick();
    void onPower();
    void onSaveConfig();
    void onRestoreDefaults();
    void onCertClicked(bool checked);
    void onCertPollTimeout();
    void onCertProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onToggleTheme();

private:
    QWidget *buildSide();
    QWidget *buildStatusPage();
    QWidget *buildLogPage();
    QWidget *buildConfigPage();
    void buildTray();
    void switchPage(int idx);
    void refreshTheme();
    void updateStatusUI(ServerManager::State state);
    void updateSubText(ServerManager::State state);
    void updateStatusDetails();
    void updateAddressDisplay();
    void updateTrayMenu();

    void loadFieldsFromConfig();
    void markDirty();
    void setDirty(bool dirty);
    void showConfigFeedback(const QString &text, bool ok);
    void openSourceDialog();
    void chooseSourcesForForm();
    void applySourcesNow(const QString &sources);

    void initLogFile();
    void appendLogFile(const QString &line);
    void rotateLogFile();

    QString proxyAddress() const;
    QString sourcesLabel() const;
    QString findCaCert() const;
    bool certificateInstalled() const;
    void refreshCertificateState();
    void refreshHttpsHint();
    bool confirmCertInstall(bool needGenerate, quint16 httpsPort);
    bool confirmCertRemoval();
    void setCertBusy(bool busy);
    void beginCertInstall(const QString &cert);
    void beginCertRemoval();
    void launchCertProcess(const QString &program, const QStringList &args);
    void finishCertOperation(const QString &message);

    ServerConfig m_cfg;
    ServerManager m_mgr;

    // 侧栏
    QPushButton *m_navState = nullptr, *m_navLog = nullptr, *m_navCfg = nullptr;
    QPushButton *m_themeBtn = nullptr, *m_updateBtn = nullptr;

    // 状态页
    QLabel *m_badge = nullptr, *m_addr = nullptr, *m_sub = nullptr;
    QLabel *m_httpsSummary = nullptr, *m_sourceSummary = nullptr, *m_modeSummary = nullptr;
    QLabel *m_errorLabel = nullptr;
    QPushButton *m_power = nullptr, *m_sourceSwitchBtn = nullptr, *m_httpsManageBtn = nullptr, *m_pacBtn = nullptr;
    QTimer m_tick;

    // 日志页
    QPlainTextEdit *m_log = nullptr;
    QPushButton *m_logClearBtn = nullptr, *m_logCopyBtn = nullptr, *m_logFolderBtn = nullptr;
    QPushButton *m_logAutoScrollBtn = nullptr;
    bool m_logAutoScroll = true;
    QFile m_logFile;
    QString m_logDir;

    // 配置页
    QLineEdit *m_host = nullptr, *m_sources = nullptr;
    QSpinBox *m_port = nullptr, *m_httpsPort = nullptr;
    QCheckBox *m_strict = nullptr, *m_autostart = nullptr, *m_cert = nullptr;
    QLabel *m_httpsHint = nullptr, *m_dirtyLabel = nullptr, *m_configFeedback = nullptr;
    QPushButton *m_saveBtn = nullptr, *m_restoreBtn = nullptr, *m_editSourcesBtn = nullptr;

    QStackedWidget *m_stack = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr, *m_traySourceMenu = nullptr;
    QAction *m_trayStatus = nullptr, *m_trayPower = nullptr, *m_trayCopy = nullptr;

    QTimer *m_certPoll = nullptr;
    QProcess *m_certProc = nullptr;
    int m_certTries = 0;
    bool m_certInstalling = false;
    bool m_certBusy = false;
    bool m_certInstalled = false;
    CertHelpers::CertificateInfo m_certInfo;
    int m_addrCopySeq = 0;
    bool m_addrCopied = false;
    bool m_quitting = false;
    bool m_dirty = false;
    bool m_updatingFields = false;
};
