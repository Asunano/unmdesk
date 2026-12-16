#pragma once

#include <QProcess>
#include <QObject>
#include <QTimer>
#include "core/config.h"

// 定位并管理 UnblockNeteaseMusic server 子进程。
// 设计沿袭 DroidBox 的经验：
//  - 崩溃按指数退避重启（1s 起，封顶 60s，连败 8 次放弃），存活 >60s 清零计数
//  - 日志走信号交给 UI/日志窗，绝不阻塞
class ServerManager : public QObject
{
    Q_OBJECT
public:
    explicit ServerManager(QObject *parent = nullptr);

    void setConfig(const ServerConfig &cfg);
    bool start();        // false = 找不到 server 程序
    void restart();      // 停止 + 立即按新配置拉起
    void stop();
    bool running() const { return m_proc != nullptr; }
    qint64 startedAtSecs() const { return m_startedAt / 1000; }
    QString programDescription() const { return m_desc; }

signals:
    void log(const QString &line);
    void stateChanged(bool running);

private:
    bool findProgram();
    void onFinished(int exitCode, QProcess::ExitStatus status, bool userStop);
    void scheduleRestart();

    ServerConfig m_cfg;
    QProcess *m_proc = nullptr;
    QString m_program;      // 启动程序（node 或 server 二进制）
    QStringList m_args;
    QString m_desc;
    QTimer m_restartTimer;
    int m_failCount = 0;
    qint64 m_startedAt = 0;
    bool m_pendingStart = false; // restart() 异步链：stop 完成后自动按新配置拉起
};
