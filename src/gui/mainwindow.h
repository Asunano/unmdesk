#pragma once

#include <QMainWindow>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QSystemTrayIcon>
#include <QTimer>
#include "core/config.h"
#include "core/servermanager.h"

class QLineEdit;
class QCheckBox;
class QSpinBox;

// 终稿 UI：左侧栏导航（状态/日志/配置）+ B 风格全屏居中状态页 + 双主题。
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
    void onStateChanged(bool running);
    void onTick();            // 每秒刷新运行时长
    void onPower();           // 状态页圆形电源键
    void onSaveConfig();
    void onRestoreDefaults();
    void onInstallCert(bool checked);
    void installCertNow(const QString &cert);
    void onToggleTheme();

private:
    QWidget *buildSide();
    QWidget *buildStatusPage();
    QWidget *buildLogPage();
    QWidget *buildConfigPage();
    void buildTray();
    void switchPage(int idx);
    void refreshTheme();
    void updateStatusUI(bool running);
    QString findCaCert() const;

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
    int m_certTries = 0;
    bool m_quitting = false;
};
