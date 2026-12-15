#pragma once

#include <QString>
#include <QSettings>
#include <QVersionNumber>

// UnblockNeteaseMusic server 的参数模型（与 server 的 CLI 参数一一映射）。
// 后续上游加参数时在此扩展 + toArgs() 同步。
struct ServerConfig
{
    QString host = QStringLiteral("127.0.0.1");       // 监听地址
    quint16 port = 23332;                             // 避开常见的 8080
    quint16 httpsPort = 0;                            // 0 = 不启用 HTTPS
    QString sources = QStringLiteral("netease kuwo"); // 音源
    bool followSourceOrder = false;                   // 按音源顺序匹配
    bool strict = false;                              // 严格模式

    // 启动参数拼装（不含程序名）
    QStringList toArgs() const
    {
        QStringList args;
        args << QStringLiteral("-a") << host;
        args << QStringLiteral("-p") << QString::number(port);
        if (httpsPort > 0)
            args << QStringLiteral("--https") << QString::number(httpsPort);
        if (!sources.isEmpty())
            args << QStringLiteral("-o") << sources;
        if (followSourceOrder)
            args << QStringLiteral("--follow-source-order");
        if (strict)
            args << QStringLiteral("--strict");
        return args;
    }

    // 持久化（QSettings，组织/应用名在 main 里设置）
    void load(QSettings *s)
    {
        host = s->value(QStringLiteral("host"), host).toString();
        port = quint16(s->value(QStringLiteral("port"), port).toUInt());
        httpsPort = quint16(s->value(QStringLiteral("httpsPort"), httpsPort).toUInt());
        sources = s->value(QStringLiteral("sources"), sources).toString();
        followSourceOrder = s->value(QStringLiteral("followSourceOrder"), followSourceOrder).toBool();
        strict = s->value(QStringLiteral("strict"), strict).toBool();
    }
    void save(QSettings *s) const
    {
        s->setValue(QStringLiteral("host"), host);
        s->setValue(QStringLiteral("port"), port);
        s->setValue(QStringLiteral("httpsPort"), httpsPort);
        s->setValue(QStringLiteral("sources"), sources);
        s->setValue(QStringLiteral("followSourceOrder"), followSourceOrder);
        s->setValue(QStringLiteral("strict"), strict);
    }
};
