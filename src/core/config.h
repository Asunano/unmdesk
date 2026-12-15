#pragma once

#include <QString>

// UnblockNeteaseMusic server 的参数模型（与 server 的 CLI 参数一一映射）。
// 后续上游加参数时在此扩展 + loadArgs() 同步。
struct ServerConfig
{
    QString host = QStringLiteral("127.0.0.1");   // 监听地址
    quint16 port = 23332;                          // 避开常见的 8080
    quint16 httpsPort = 0;                         // 0 = 不启用 HTTPS
    QString sources = QStringLiteral("netease kuwo"); // 音源
    bool followSourceOrder = false;                // 按音源顺序匹配
    bool strict = false;                           // 严格模式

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
};
