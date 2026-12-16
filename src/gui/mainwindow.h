#pragma once

#include <QLabel>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>

#include "core/config.h"
#include "core/servermanager.h"

class QCheckBox;
class QLineEdit;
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
    void updateAddressDisplay();
    QString proxyAddress() const;
    QString sourcesLabel() const;
    QString findCaCert() const;
    bool certificateInstalled() const;
    bool confirmCertInstall(bool needGenerate);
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
    QPushButton *m_themeBtn = nullptr;

    // 状态页
    QLabel *m_badge = nullptr, *m_addr = nullptr, *m_sub = nullptr;
    QPushButton *m_power = nullptr;
    QTimer m_tick;

    // 日志页
    QPlainTextEdit *m_log = nullptr;

    // 配置页
    QLineEdit *m_host = nullptr, *m_sources = nullptr;
    QSpinBox *m_port = nullptr, *m_httpsPort = nullptr;
    QCheckBox *m_strict = nullptr, *m_autostart = nullptr, *m_cert = nullptr;

    QStackedWidget *m_stack = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QTimer *m_certPoll = nullptr;
    QProcess *m_certProc = nullptr;
    int m_certTries = 0;
    bool m_certInstalling = false;
    bool m_certBusy = false;
    int m_addrCopySeq = 0;
    bool m_addrCopied = false;
    bool m_quitting = false;
};
