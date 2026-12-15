#include "core/servermanager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>

ServerManager::ServerManager(QObject *parent)
    : QObject(parent)
{
    m_restartTimer.setSingleShot(true);
    connect(&m_restartTimer, &QTimer::timeout, this, [this]() { start(); });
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

bool ServerManager::start()
{
    if (m_proc)
        return true;

    if (m_program.isEmpty() && !findProgram()) {
        emit log(QStringLiteral("未找到 UnblockNeteaseMusic server（unblock*/server* 目录或可执行文件），无法启动"));
        return false;
    }

    auto *proc = new QProcess(this);
    proc->setProgram(m_program);
    proc->setArguments(m_args + m_cfg.toArgs());
    proc->setWorkingDirectory(QCoreApplication::applicationDirPath());
    // 日志只读，合并 stderr（server 的输出主要走 stderr）
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        const QStringList lines =
            QString::fromLocal8Bit(proc->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &l : lines)
            emit log(l.trimmed());
    });

    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus st) {
        emit stateChanged(false);
        emit log(QStringLiteral("server 已退出 (exit=%1, %2)")
                     .arg(code)
                     .arg(st == QProcess::CrashExit ? QStringLiteral("crash") : QStringLiteral("normal")));
        proc->deleteLater();
        if (m_proc == proc)
            m_proc = nullptr;
        onFinished(code, st);
    });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError e) {
        emit log(QStringLiteral("进程错误(%1): %2").arg(int(e)).arg(proc->errorString()));
    });

    m_proc = proc;
    QElapsedTimer t;
    t.start();
    m_startedAt = QDateTime::currentMSecsSinceEpoch();
    proc->start();
    emit stateChanged(true);
    emit log(QStringLiteral("server 启动: %1 %2").arg(m_program, (m_args + m_cfg.toArgs()).join(QLatin1Char(' '))));
    return true;
}

void ServerManager::restart()
{
    stop();
    m_failCount = 0;
    start();
}

void ServerManager::stop()
{
    m_restartTimer.stop(); // 主动停止不触发退避重启
    m_userStop = true;
    if (!m_proc)
        return;
    auto *proc = m_proc;
    m_proc = nullptr;
    proc->terminate();
    if (!proc->waitForFinished(3000))
        proc->kill();
}

void ServerManager::onFinished(int, QProcess::ExitStatus status)
{
    // Windows 上 server 是无窗口控制台程序，terminate()（投递 WM_CLOSE）无效，
    // 最终靠 kill()（TerminateProcess）结束 → 表现为 CrashExit。
    // 因此不能用 status 区分用户停止和真崩溃，必须用 m_userStop 标志。
    if (m_userStop) {
        m_userStop = false;
        m_failCount = 0;
        return;
    }
    if (status != QProcess::CrashExit)
        return; // server 主动正常退出不重启
    const qint64 uptime = QDateTime::currentMSecsSinceEpoch() - m_startedAt;
    if (uptime > 60000)
        m_failCount = 0; // 存活超 1 分钟，重新计数
    else
        ++m_failCount;
    scheduleRestart();
}

void ServerManager::scheduleRestart()
{
    if (m_failCount >= 8) {
        emit log(QStringLiteral("server 连续崩溃 %1 次，已停止自动重启，请检查配置").arg(m_failCount));
        m_failCount = 0;
        return;
    }
    const int delay = qMin(1000 * (1 << qMin(m_failCount, 6)), 60000);
    emit log(QStringLiteral("%1ms 后自动重启（第 %2 次）").arg(delay).arg(m_failCount));
    m_restartTimer.start(delay);
}
