#include <QtTest/QtTest>

#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>

#include "core/config.h"
#include "core/powershell.h"
#include "gui/autostart.h"

class ConfigTest : public QObject
{
    Q_OBJECT
private slots:
    void defaults();
    void toArgs();
    void sourcesParsing();
    void validation();
    void loadSanitizes();
    void saveLoadRoundTrip();
    void hostHelpers();
    void powerShellEncoding();
    void powerShellQuoting();
    void desktopExecQuoting();
    void windowsRunValue();
};

void ConfigTest::defaults()
{
    const ServerConfig c;
    QCOMPARE(c.host, QStringLiteral("127.0.0.1"));
    QCOMPARE(c.port, quint16(23332));
    QCOMPARE(c.httpsPort, quint16(0));
    QVERIFY(c.sources.isEmpty());
    QVERIFY(!c.strict);
    QCOMPARE(c.toArgs(), QStringList({ QStringLiteral("-a"), QStringLiteral("127.0.0.1"),
                                      QStringLiteral("-p"), QStringLiteral("23332") }));
}

void ConfigTest::toArgs()
{
    ServerConfig c;
    c.httpsPort = 23333;
    QCOMPARE(c.toArgs(), QStringList({ QStringLiteral("-a"), QStringLiteral("127.0.0.1"),
                                      QStringLiteral("-p"), QStringLiteral("23332:23333") }));

    c.sources = QStringLiteral(" qq  kuwo QQ netease\tmigu ");
    c.strict = true;
    QCOMPARE(c.toArgs(), QStringList({ QStringLiteral("-a"), QStringLiteral("127.0.0.1"),
                                      QStringLiteral("-p"), QStringLiteral("23332:23333"),
                                      QStringLiteral("-o"), QStringLiteral("qq"), QStringLiteral("kuwo"),
                                      QStringLiteral("migu"), QStringLiteral("--strict") }));

    ServerConfig onlyInvalid;
    onlyInvalid.sources = QStringLiteral("netease bogus");
    QCOMPARE(onlyInvalid.toArgs(), QStringList({ QStringLiteral("-a"), QStringLiteral("127.0.0.1"),
                                                QStringLiteral("-p"), QStringLiteral("23332") }));
}

void ConfigTest::sourcesParsing()
{
    ServerConfig c;
    c.sources = QStringLiteral(" KUWO\tqq  kuwo\nnetease ");
    QCOMPARE(c.parsedSources(), QStringList({ QStringLiteral("kuwo"), QStringLiteral("qq") }));
    QCOMPARE(c.normalizedSources(), QStringLiteral("kuwo qq"));
    QCOMPARE(c.invalidSources(), QStringList({ QStringLiteral("netease") }));
}

void ConfigTest::validation()
{
    ServerConfig c;
    QVERIFY(c.validate().isEmpty());

    c.port = 0;
    QVERIFY(!c.validate().isEmpty());

    c = ServerConfig{};
    c.httpsPort = c.port;
    QVERIFY(!c.validate().isEmpty());

    c = ServerConfig{};
    c.host = QStringLiteral("bad host");
    QVERIFY(!c.validate().isEmpty());

    c = ServerConfig{};
    c.host = QStringLiteral("--help");
    QVERIFY(!c.validate().isEmpty());

    c = ServerConfig{};
    c.sources = QStringLiteral("qq bogus");
    QVERIFY(!c.validate().isEmpty());

    c = ServerConfig{};
    c.sources = QStringLiteral("QQ kuwo");
    QVERIFY(c.validate().isEmpty());

    c = ServerConfig{};
    c.host = QStringLiteral("0.0.0.0");
    QVERIFY(c.validate().isEmpty());
    QVERIFY(!c.isLoopbackHost());
}

void ConfigTest::loadSanitizes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("config.ini"));
    {
        QSettings s(path, QSettings::IniFormat);
        s.setValue(QStringLiteral("host"), QStringLiteral("bad host"));
        s.setValue(QStringLiteral("port"), QStringLiteral("70000"));
        s.setValue(QStringLiteral("httpsPort"), QStringLiteral("-5"));
        s.setValue(QStringLiteral("sources"), QStringLiteral("netease qq KUWO qq"));
        s.setValue(QStringLiteral("strict"), true);
    }
    ServerConfig c;
    {
        QSettings s(path, QSettings::IniFormat);
        c.load(&s);
    }
    QCOMPARE(c.host, QStringLiteral("127.0.0.1"));
    QCOMPARE(c.port, quint16(23332));
    QCOMPARE(c.httpsPort, quint16(0));
    QCOMPARE(c.sources, QStringLiteral("qq kuwo"));
    QVERIFY(c.strict);

    const QString conflictPath = dir.filePath(QStringLiteral("conflict.ini"));
    {
        QSettings s(conflictPath, QSettings::IniFormat);
        s.setValue(QStringLiteral("port"), 24000);
        s.setValue(QStringLiteral("httpsPort"), 24000);
    }
    ServerConfig conflict;
    {
        QSettings s(conflictPath, QSettings::IniFormat);
        conflict.load(&s);
    }
    QCOMPARE(conflict.port, quint16(24000));
    QCOMPARE(conflict.httpsPort, quint16(0));
}

void ConfigTest::saveLoadRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("roundtrip.ini"));

    ServerConfig a;
    a.host = QStringLiteral("0.0.0.0");
    a.port = 25000;
    a.httpsPort = 25001;
    a.sources = QStringLiteral("qq kuwo");
    a.strict = true;
    {
        QSettings s(path, QSettings::IniFormat);
        a.save(&s);
        s.sync();
        QCOMPARE(int(s.status()), int(QSettings::NoError));
    }
    ServerConfig b;
    {
        QSettings s(path, QSettings::IniFormat);
        b.load(&s);
    }
    QCOMPARE(b.host, a.host);
    QCOMPARE(b.port, a.port);
    QCOMPARE(b.httpsPort, a.httpsPort);
    QCOMPARE(b.sources, a.sources);
    QCOMPARE(b.strict, a.strict);
}

void ConfigTest::hostHelpers()
{
    QVERIFY(ServerConfig::isLoopbackHostName(QStringLiteral("127.0.0.1")));
    QVERIFY(ServerConfig::isLoopbackHostName(QStringLiteral("127.0.0.2")));
    QVERIFY(ServerConfig::isLoopbackHostName(QStringLiteral("localhost")));
    QVERIFY(ServerConfig::isLoopbackHostName(QStringLiteral("::1")));
    QVERIFY(ServerConfig::isLoopbackHostName(QStringLiteral("[::1]")));
    QVERIFY(!ServerConfig::isLoopbackHostName(QStringLiteral("0.0.0.0")));

    QVERIFY(ServerConfig::isWildcardHostName(QStringLiteral("0.0.0.0")));
    QVERIFY(ServerConfig::isWildcardHostName(QStringLiteral("::")));
    QVERIFY(!ServerConfig::isWildcardHostName(QStringLiteral("192.168.1.2")));

    QVERIFY(ServerConfig::isValidHostValue(QStringLiteral("192.168.1.2")));
    QVERIFY(ServerConfig::isValidHostValue(QStringLiteral("::1")));
    QVERIFY(!ServerConfig::isValidHostValue(QString()));
    QVERIFY(!ServerConfig::isValidHostValue(QStringLiteral("-a")));
    QVERIFY(!ServerConfig::isValidHostValue(QStringLiteral("host name")));
    QVERIFY(!ServerConfig::isValidHostValue(QStringLiteral("[::1]")));
    QVERIFY(!ServerConfig::isValidHostValue(QStringLiteral("*")));
}

void ConfigTest::powerShellEncoding()
{
    const QString script = QStringLiteral(
        "Write-Host '证书安装成功 ✓'\n& 'C:\\Program Files\\x\\certutil.exe' -addstore -f root 'C:\\a b\\ca.crt'");
    const QString encoded = PowerShell::encodeCommand(script);
    const QByteArray raw = QByteArray::fromBase64(encoded.toLatin1());
    QCOMPARE(int(raw.size()), int(script.size() * 2));

    QString decoded;
    decoded.reserve(script.size());
    for (qsizetype i = 0; i + 1 < raw.size(); i += 2) {
        const ushort lo = ushort(static_cast<unsigned char>(raw.at(i)));
        const ushort hi = ushort(static_cast<unsigned char>(raw.at(i + 1)));
        const ushort unit = ushort(lo | (hi << 8));
        decoded.append(QChar(unit));
    }
    QCOMPARE(decoded, script);
}

void ConfigTest::powerShellQuoting()
{
    QCOMPARE(PowerShell::singleQuote(QStringLiteral("C:\\O'Brien\\ca.crt")),
             QStringLiteral("C:\\O''Brien\\ca.crt"));
    QCOMPARE(PowerShell::singleQuote(QStringLiteral("plain")), QStringLiteral("plain"));
}

void ConfigTest::desktopExecQuoting()
{
    QCOMPARE(AutoStart::desktopExecQuote(QStringLiteral("/opt/UNMDesk")),
             QStringLiteral("\"/opt/UNMDesk\""));
    QCOMPARE(AutoStart::desktopExecQuote(QStringLiteral("/home/my apps/UNMDesk")),
             QStringLiteral("\"/home/my apps/UNMDesk\""));
    QCOMPARE(AutoStart::desktopExecQuote(QStringLiteral("/home/a$b/100%/UNMDesk")),
             QStringLiteral("\"/home/a\\$b/100%%/UNMDesk\""));
    QCOMPARE(AutoStart::desktopExecQuote(QStringLiteral("/home/a\"b/UNMDesk")),
             QStringLiteral("\"/home/a\\\"b/UNMDesk\""));
    const QString entry = AutoStart::buildDesktopEntry(QStringLiteral("/home/my apps/UNMDesk"));
    QVERIFY(entry.contains(QStringLiteral("Exec=\"/home/my apps/UNMDesk\" --minimized\n")));
}

void ConfigTest::windowsRunValue()
{
    QCOMPARE(AutoStart::buildWindowsRunValue(QStringLiteral("C:\\Program Files\\UNMDesk\\UNMDesk.exe")),
             QStringLiteral("\"C:\\Program Files\\UNMDesk\\UNMDesk.exe\" --minimized"));
}

QTEST_GUILESS_MAIN(ConfigTest)
#include "test_config.moc"
