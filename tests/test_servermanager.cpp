#include <QtTest/QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QTcpServer>
#include <QTemporaryDir>

#include <memory>

#include "core/config.h"
#include "core/servermanager.h"

namespace
{
constexpr int kWaitMs = 12000;

QString fakeExeName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("unblock_fake.exe");
#else
    return QStringLiteral("unblock_fake");
#endif
}

struct LogCollector
{
    QStringList lines;

    bool contains(const QString &needle) const
    {
        for (const QString &line : lines) {
            if (line.contains(needle))
                return true;
        }
        return false;
    }

    QString find(const QString &needle) const
    {
        for (const QString &line : lines) {
            if (line.contains(needle))
                return line;
        }
        return QString();
    }
};

int countStartsWith(const QStringList &lines, const QString &prefix)
{
    int n = 0;
    for (const QString &line : lines) {
        if (line.startsWith(prefix))
            ++n;
    }
    return n;
}

QStringList readArgs(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

// 临时把 applicationDirPath 下的 unblock_fake 移走（hide=true），
// 或替换成不可执行/损坏的文件（hide=false），析构时恢复。
class FakeSwapper
{
public:
    explicit FakeSwapper(bool hide)
    {
        const QDir dir(QCoreApplication::applicationDirPath());
        m_fake = dir.filePath(fakeExeName());
        m_backup = dir.filePath(QStringLiteral("fake_real.bak"));
        QFile::remove(m_backup);
        m_swapped = QFile::rename(m_fake, m_backup);
        if (!m_swapped || hide)
            return;
        QFile f(m_fake);
        if (f.open(QIODevice::WriteOnly)) {
            f.write("this is not a valid executable\n");
            f.close();
        }
#ifndef Q_OS_WIN
        QFile::setPermissions(m_fake, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                          | QFileDevice::ExeOwner);
#endif
    }

    ~FakeSwapper() { restore(); }
    FakeSwapper(const FakeSwapper &) = delete;
    FakeSwapper &operator=(const FakeSwapper &) = delete;

    bool ok() const { return m_swapped; }

    void restore()
    {
        if (!m_swapped)
            return;
        m_swapped = false;
        QFile::remove(m_fake);
        QFile::rename(m_backup, m_fake);
    }

private:
    QString m_fake;
    QString m_backup;
    bool m_swapped = false;
};
} // namespace

class ServerManagerTest : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void startsAndParsesBufferedUtf8Logs();
    void normalExitDoesNotRestart();
    void restartAppliesNewConfig();
    void rapidStopStartQueuesSecondStart();
    void failedToStartRecoversAndBacksOff();
    void missingProgramReturnsFalse();
    void portConflictIsReportedBeforeLaunch();
    void staysStartingWithoutReadinessLog();
#ifndef Q_OS_WIN
    void crashTriggersBackoffRestart();
#endif

private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_argsFile;
};

void ServerManagerTest::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dir->isValid());
    m_argsFile = m_dir->filePath(QStringLiteral("args.txt"));
    qputenv("UNMDESK_FAKE_ARGS_FILE", m_argsFile.toLocal8Bit());
    qputenv("UNMDESK_FAKE_MODE", "stay");
}

void ServerManagerTest::cleanup()
{
    qunsetenv("UNMDESK_FAKE_ARGS_FILE");
    qunsetenv("UNMDESK_FAKE_MODE");
    m_dir.reset();
}

void ServerManagerTest::startsAndParsesBufferedUtf8Logs()
{
    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    ServerConfig cfg;
    cfg.port = 24001;
    cfg.sources = QStringLiteral("qq kuwo");
    cfg.strict = true;
    mgr.setConfig(cfg);
    QVERIFY(mgr.start());
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Running), kWaitMs);
    QVERIFY(mgr.readyConfirmed());

    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("fake server started")), kWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("partial line")), kWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("中文日志")), kWaitMs);
    // 被拆开发送的行不应作为两条半行日志出现
    QVERIFY(!logs.lines.contains(QStringLiteral("partial")));
    QVERIFY(!logs.lines.contains(QStringLiteral("line")));

    QTRY_VERIFY_WITH_TIMEOUT(readArgs(m_argsFile).contains(QStringLiteral("24001")), kWaitMs);
    QCOMPARE(readArgs(m_argsFile),
             QStringList({ QStringLiteral("-a"), QStringLiteral("127.0.0.1"),
                           QStringLiteral("-p"), QStringLiteral("24001"),
                           QStringLiteral("-o"), QStringLiteral("qq"), QStringLiteral("kuwo"),
                           QStringLiteral("--strict") }));

    mgr.stop();
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);
    QVERIFY(logs.contains(QStringLiteral("server 已停止")));
    QVERIFY(!logs.contains(QStringLiteral("crash")));
}

void ServerManagerTest::normalExitDoesNotRestart()
{
    qputenv("UNMDESK_FAKE_MODE", "exit3");
    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    mgr.setConfig(ServerConfig{});
    QVERIFY(mgr.start());
    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("exit=3, normal")), kWaitMs);
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);

    QTest::qWait(1500); // 超过首次退避 1s，确认正常退出不会触发自动重启
    QVERIFY(!logs.contains(QStringLiteral("后自动重启")));
    QCOMPARE(countStartsWith(logs.lines, QStringLiteral("server 启动:")), 1);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopped));
}

void ServerManagerTest::restartAppliesNewConfig()
{
    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    ServerConfig cfg;
    cfg.port = 24011;
    mgr.setConfig(cfg);
    QVERIFY(mgr.start());
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Running), kWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(readArgs(m_argsFile).contains(QStringLiteral("24011")), kWaitMs);

    cfg.port = 24012;
    mgr.setConfig(cfg);
    mgr.restart();
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopping));
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Running), kWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(readArgs(m_argsFile).contains(QStringLiteral("24012")), kWaitMs);
    QVERIFY(!readArgs(m_argsFile).contains(QStringLiteral("24011")));

    // 旧进程的 finished 不应把新进程的状态覆盖成 Stopped
    QTest::qWait(300);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Running));

    mgr.stop();
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);
}

void ServerManagerTest::rapidStopStartQueuesSecondStart()
{
    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    mgr.setConfig(ServerConfig{});
    QVERIFY(mgr.start());
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Running), kWaitMs);

    // 停止过程中再次请求启动：应排队，不能并发拉起第二个进程
    mgr.stop();
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopping));
    QVERIFY(mgr.start());
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopping));
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Running), kWaitMs);
    QTest::qWait(400);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Running));
    QCOMPARE(countStartsWith(logs.lines, QStringLiteral("server 启动:")), 2);

    // 连续两次 restart 同样只应保留一个待启动请求
    mgr.restart();
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopping));
    mgr.restart();
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopping));
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Running), kWaitMs);
    QTest::qWait(400);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Running));
    QCOMPARE(countStartsWith(logs.lines, QStringLiteral("server 启动:")), 3);

    mgr.stop();
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);
}

void ServerManagerTest::failedToStartRecoversAndBacksOff()
{
    FakeSwapper invalid(false);
    QVERIFY(invalid.ok());

    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    mgr.setConfig(ServerConfig{});
    QVERIFY(mgr.start());
    // FailedToStart 不发 finished：管理器必须自行回到 Stopped 并安排退避重启
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);
    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("连续失败第 1 次")), kWaitMs);
    const QString scheduled = logs.find(QStringLiteral("后自动重启"));
    QVERIFY2(scheduled.startsWith(QStringLiteral("1000ms ")), qPrintable(scheduled));
    QVERIFY(!mgr.running());

    mgr.stop(); // 取消待执行的自动重启
    QTest::qWait(1200);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopped));
    QCOMPARE(countStartsWith(logs.lines, QStringLiteral("server 启动:")), 1);
}

void ServerManagerTest::missingProgramReturnsFalse()
{
    FakeSwapper hidden(true);
    QVERIFY(hidden.ok());

    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    mgr.setConfig(ServerConfig{});
    QVERIFY(!mgr.start());
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopped));
    QVERIFY(logs.contains(QStringLiteral("未找到 UnblockNeteaseMusic server")));
}

void ServerManagerTest::portConflictIsReportedBeforeLaunch()
{
    QTcpServer blocker;
    QVERIFY(blocker.listen(QHostAddress::LocalHost, 0));
    const quint16 busyPort = blocker.serverPort();
    QVERIFY(busyPort > 0);

    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    ServerConfig cfg;
    cfg.port = busyPort;
    mgr.setConfig(cfg);
    QVERIFY(!mgr.start());
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopped));
    QVERIFY(mgr.lastError().contains(QString::number(busyPort)));
    QVERIFY(mgr.lastError().contains(QStringLiteral("HTTP")));
    QVERIFY(logs.contains(QStringLiteral("端口 %1").arg(busyPort)));
    blocker.close();
}

void ServerManagerTest::staysStartingWithoutReadinessLog()
{
    qputenv("UNMDESK_FAKE_MODE", "noready");
    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    mgr.setConfig(ServerConfig{});
    QVERIFY(mgr.start());
    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("fake server started")), 5000);
    QTest::qWait(500);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Starting));
    QVERIFY(!mgr.readyConfirmed());
    mgr.stop();
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);
}

#ifndef Q_OS_WIN
void ServerManagerTest::crashTriggersBackoffRestart()
{
    qputenv("UNMDESK_FAKE_MODE", "crash");
    LogCollector logs;
    ServerManager mgr;
    connect(&mgr, &ServerManager::log, &mgr, [&logs](const QString &line) { logs.lines << line; });

    mgr.setConfig(ServerConfig{});
    QVERIFY(mgr.start());
    QTRY_VERIFY_WITH_TIMEOUT(logs.contains(QStringLiteral("连续失败第 1 次")), 5000);
    const QString scheduled = logs.find(QStringLiteral("后自动重启"));
    QVERIFY2(scheduled.startsWith(QStringLiteral("1000ms ")), qPrintable(scheduled));
    QVERIFY(logs.contains(QStringLiteral("crash")));

    // 约 1s 后应看到第二次启动
    QTRY_VERIFY_WITH_TIMEOUT(countStartsWith(logs.lines, QStringLiteral("server 启动:")) >= 2, 5000);
    mgr.stop();
    QTRY_COMPARE_WITH_TIMEOUT(int(mgr.state()), int(ServerManager::State::Stopped), kWaitMs);
    QCOMPARE(int(mgr.state()), int(ServerManager::State::Stopped));
}
#endif

QTEST_GUILESS_MAIN(ServerManagerTest)
#include "test_servermanager.moc"
