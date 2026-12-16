#include "core/servermanager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>

ServerManager::ServerManager(QObject *parent)
    : QObject(parent)
{
    m_restartTimer.setSingleShot(true);
    connect(&m_restartTimer, &QTimer::timeout, this, [this]() {
        if (m_state == State::Stopped)
            launchProcess();
    });
}

ServerManager::~ServerManager()
{
    m_restartTimer.stop();
    if (m_proc) {
        QProcess *proc = m_proc;
        m_proc = nullptr;
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->waitForFinished(3000);
        }
    }
}

void ServerManager::setConfig(const ServerConfig &cfg)
{
    m_cfg = cfg;
    findProgram(); // 配置变了重定位
}

bool ServerManager::findProgram()
{
    m_program.clear();
    m_args.clear();
    m_desc.clear();

    const QDir appDir(QCoreApplication::applicationDirPath());

    // 形态一：server 目录（app.js + node）
    const QStringList dirFilters { QStringLiteral("unblock*"), QStringLiteral("server*") };
    for (const QFileInfo &entry :
         appDir.entryInfoList(dirFilters, QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir dir(entry.absoluteFilePath());
        if (dir.exists(QStringLiteral("app.js"))) {
            // node 在 PATH 中查找
            m_program = QStringLiteral("node");
            m_args = QStringList { dir.filePath(QStringLiteral("app.js")) };
            m_desc = QStringLiteral("node + %1/app.js").arg(dir.dirName());
            return true;
        }
    }

    // 形态二：上游预编译 bundle / 独立可执行文件
    for (const QFileInfo &entry :
         appDir.entryInfoList(QStringList { QStringLiteral("unblock*.exe"), QStringLiteral("unblock*") },
                              QDir::Files | QDir::Executable)) {
        m_program = entry.filePath();
        m_args.clear();
        m_desc = entry.fileName();
        return true;
    }

    return false;
}

void ServerManager::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged(state);
}

bool ServerManager::start()
{
    // 正在停止旧进程：排队，等 finished 后再启动，避免两个进程抢同一端口
    if (m_state == State::Stopping) {
        m_pendingStart = true;
        m_failCount = 0; // 视为用户手动重新开始一轮连续失败计数
        return true;
    }
    if (m_state != State::Stopped)
        return true;
    m_restartTimer.stop();
    m_pendingStart = false;
    m_failCount = 0;
    return launchProcess();
}

void ServerManager::restart()
{
    if (m_state == State::Stopped) {
        m_restartTimer.stop();
        m_pendingStart = false;
        m_failCount = 0;
        launchProcess();
        return;
    }
    m_failCount = 0;
    m_pendingStart = true;
    if (m_state == State::Stopping)
        return; // 已在停止中，旧进程结束后自动按最新配置启动
    stopInternal();
}

void ServerManager::stop()
{
    m_restartTimer.stop();
    m_pendingStart = false;
    if (m_state == State::Stopped || m_state == State::Stopping)
        return;
    stopInternal();
}

void ServerManager::stopInternal()
{
    m_restartTimer.stop();
    if (m_state == State::Stopped || m_state == State::Stopping)
        return;

    QProcess *proc = m_proc;
    if (!proc) {
        // 理论上不应出现；兜底回到 Stopped，避免卡死在 Starting/Running
        setState(State::Stopped);
        return;
    }
    proc->setProperty("userStop", true); // 标志挂在进程上，不污染后续新进程
    setState(State::Stopping);
#ifdef Q_OS_WIN
    // Windows 上 terminate() 对无窗口控制台程序无效（只投递 WM_CLOSE），直接强杀；
    // 否则停止要空等 2 秒，并会以 Qt 的 0xf291 强杀退出码刷出误导性的 crash 日志
    proc->kill();
#else
    proc->terminate();
    // 异步等待，2s 后仍活着才强杀
    QTimer::singleShot(2000, proc, [proc]() {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
    });
#endif
}

bool ServerManager::launchProcess()
{
    if (m_state != State::Stopped || m_proc)
        return true;

    if (m_program.isEmpty() && !findProgram()) {
        emit log(QStringLiteral("未找到 UnblockNeteaseMusic server（unblock*/server* 目录或可执行文件），无法启动"));
        return false;
    }

    const QStringList allArgs = m_args + m_cfg.toArgs();
    auto *proc = new QProcess(this);
    proc->setProgram(m_program);
    proc->setArguments(allArgs);
    proc->setWorkingDirectory(QCoreApplication::applicationDirPath());
    // 日志只读，合并 stderr（server 的输出主要走 stderr）
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::started, this, [this, proc]() { onProcessStarted(proc); });
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() { drainOutput(proc); });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc](int code, QProcess::ExitStatus st) {
        onProcessFinished(proc, code, st);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError e) {
        onProcessError(proc, e);
    });

    m_logBuffer.clear();
    m_proc = proc;
    m_startedAt = 0;
    setState(State::Starting);
    emit log(QStringLiteral("server 启动: %1 %2").arg(m_program, allArgs.join(QLatin1Char(' '))));
    proc->start();
    return true;
}

void ServerManager::onProcessStarted(QProcess *proc)
{
    if (proc != m_proc)
        return;
    m_startedAt = QDateTime::currentMSecsSinceEpoch();
    if (m_state == State::Starting)
        setState(State::Running);
}

void ServerManager::drainOutput(QProcess *proc)
{
    if (proc != m_proc)
        return;
    m_logBuffer.append(proc->readAllStandardOutput());
    qsizetype nl = -1;
    while ((nl = m_logBuffer.indexOf('\n')) >= 0) {
        QByteArray line = m_logBuffer.left(nl);
        m_logBuffer.remove(0, nl + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (!line.isEmpty())
            emit log(QString::fromUtf8(line));
    }
}

void ServerManager::flushOutput()
{
    if (m_logBuffer.isEmpty())
        return;
    QByteArray line = m_logBuffer;
    m_logBuffer.clear();
    if (line.endsWith('\r'))
        line.chop(1);
    if (!line.isEmpty())
        emit log(QString::fromUtf8(line));
}

void ServerManager::onProcessError(QProcess *proc, QProcess::ProcessError error)
{
    if (proc != m_proc)
        return;
    const bool userStop = proc->property("userStop").toBool();
    if (error == QProcess::FailedToStart) {
        if (!userStop)
            emit log(QStringLiteral("进程错误(%1): %2").arg(int(error)).arg(proc->errorString()));
        handleStartFailure(proc);
        return;
    }
    if (userStop)
        return; // 主动停止/强杀产生的 Crashed 等错误不是异常
    emit log(QStringLiteral("进程错误(%1): %2").arg(int(error)).arg(proc->errorString()));
}

void ServerManager::handleStartFailure(QProcess *proc)
{
    // Qt 在 FailedToStart 时只发 errorOccurred，不会发 finished。
    // 这里必须自己清理进程状态并进入重启/停止收尾，否则会永远停在 Starting。
    if (proc != m_proc)
        return;
    const bool userStop = proc->property("userStop").toBool();
    m_proc = nullptr;
    m_startedAt = 0;
    m_logBuffer.clear();
    proc->disconnect(this);
    proc->deleteLater();
    setState(State::Stopped);

    if (userStop) {
        if (m_pendingStart) {
            m_pendingStart = false;
            launchProcess();
        }
        return;
    }
    ++m_failCount;
    scheduleRestart();
}

void ServerManager::onProcessFinished(QProcess *proc, int exitCode, QProcess::ExitStatus status)
{
    if (proc != m_proc)
        return;

    drainOutput(proc);
    flushOutput();
    const bool userStop = proc->property("userStop").toBool();
    if (userStop) {
        emit log(QStringLiteral("server 已停止"));
    } else {
        emit log(QStringLiteral("server 已退出 (exit=%1, %2)")
                     .arg(exitCode)
                     .arg(status == QProcess::CrashExit ? QStringLiteral("crash") : QStringLiteral("normal")));
    }
    m_proc = nullptr;
    proc->deleteLater();
    setState(State::Stopped);

    if (userStop) {
        m_startedAt = 0;
        if (m_pendingStart) {
            m_pendingStart = false;
            launchProcess(); // restart()/stop 期间 start() 的后半段
        }
        return;
    }
    if (status != QProcess::CrashExit) {
        m_startedAt = 0;
        return; // server 主动正常退出不重启
    }
    handleCrash();
}

void ServerManager::handleCrash()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 uptime = m_startedAt > 0 ? now - m_startedAt : 0;
    m_startedAt = 0;
    if (uptime > 60000)
        m_failCount = 0; // 存活超 1 分钟，重新计数
    ++m_failCount;
    scheduleRestart();
}

void ServerManager::scheduleRestart()
{
    m_pendingStart = false;
    if (m_state != State::Stopped)
        return;
    if (m_failCount >= 8) {
        emit log(QStringLiteral("server 连续失败 %1 次，已停止自动重启，请检查配置或 server 文件").arg(m_failCount));
        m_failCount = 0;
        return;
    }
    // 第 1 次失败 → 1s，第 2 次 → 2s，…，第 7 次 → 60s 封顶
    const int delay = qMin(1000 * (1 << (m_failCount - 1)), 60000);
    emit log(QStringLiteral("%1ms 后自动重启（连续失败第 %2 次）").arg(delay).arg(m_failCount));
    m_restartTimer.start(delay);
}
