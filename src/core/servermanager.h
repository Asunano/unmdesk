#pragma once

#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include "core/config.h"

// 定位并管理 UnblockNeteaseMusic server 子进程。
//  - 显式状态机：Stopped / Starting / Running / Stopping
//  - 失败按指数退避重启（首次 1s 起、倍增至 60s 封顶，连续 8 次失败后停止）
//  - 运行超过 60s 后清零连续失败计数
//  - 日志按 UTF-8 行缓冲后通过信号交给 UI/日志窗，不阻塞事件循环
class ServerManager : public QObject
{
    Q_OBJECT
public:
    enum class State { Stopped, Starting, Running, Stopping };
    Q_ENUM(State)

    explicit ServerManager(QObject *parent = nullptr);
    ~ServerManager() override;

    ServerManager(const ServerManager &) = delete;
    ServerManager &operator=(const ServerManager &) = delete;

    void setConfig(const ServerConfig &cfg);
    bool start(); // false = 找不到 server 程序；异步启动结果通过 stateChanged/log 通知
    void restart(); // 停止后按当前配置拉起；停止过程中调用会排队，不会并发拉起第二个进程
    void stop();

    State state() const { return m_state; }
    bool running() const { return m_state == State::Starting || m_state == State::Running; }
    bool readyConfirmed() const { return m_readyConfirmed; }
    bool retryPending() const { return m_restartTimer.isActive(); }
    QString lastError() const { return m_lastError; }
    qint64 startedAtSecs() const { return m_startedAt / 1000; }
    QString programDescription() const { return m_desc; }

signals:
    void log(const QString &line);
    void stateChanged(ServerManager::State state);

private:
    bool findProgram();
    bool launchProcess();
    void stopInternal();
    void setState(State state);
    void onProcessStarted(QProcess *proc);
    void onProcessFinished(QProcess *proc, int exitCode, QProcess::ExitStatus status);
    void onProcessError(QProcess *proc, QProcess::ProcessError error);
    void handleStartFailure(QProcess *proc);
    void handleCrash();
    void scheduleRestart();
    void markReady(bool confirmed);
    void handleReadyTimeout();
    void handleOutputLine(const QString &line);
    QString checkPortsAvailable() const;
    void drainOutput(QProcess *proc);
    void flushOutput();

    ServerConfig m_cfg;
    State m_state = State::Stopped;
    QProcess *m_proc = nullptr;
    QString m_program; // 启动程序（node 或 server 二进制）
    QStringList m_args;
    QString m_desc;
    QByteArray m_logBuffer;
    QTimer m_restartTimer;
    QTimer m_readyTimer;
    int m_failCount = 0;
    qint64 m_startedAt = 0;
    bool m_pendingStart = false; // 停止过程中收到的启动请求：旧进程结束后再拉起
    bool m_readyConfirmed = false;
    QString m_lastError;
    QString m_runtimeErrorHint;
};
