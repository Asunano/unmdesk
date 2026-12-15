#pragma once

#include <QMainWindow>
#include <QPlainTextEdit>
#include <QLabel>
#include <QPushButton>
#include <QSystemTrayIcon>
#include "core/config.h"
#include "core/servermanager.h"

class QMenu;

// 主窗：状态行 + 实时日志 + 启停/配置按钮；托盘菜单同步动作。
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *e) override; // 关窗=隐藏到托盘，托盘退出才真正退出

private slots:
    void onConfig();
    void onStartStop();
    void onLog(const QString &line);
    void onStateChanged(bool running);
    void onTrayActivated(QSystemTrayIcon::ActivationReason reason);

private:
    void buildTray();

    ServerConfig m_cfg;
    ServerManager m_mgr;
    QLabel *m_status;
    QPlainTextEdit *m_log;
    QPushButton *m_startStop;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    bool m_quitting = false;
};
