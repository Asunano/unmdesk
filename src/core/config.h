#pragma once

#include <QString>
#include <QSettings>
#include <QVersionNumber>

// UnblockNeteaseMusic server 的参数模型（与 server 的 CLI 参数一一映射）。
// 后续上游加参数时在此扩展 + toArgs() 同步。
struct ServerConfig
{
    QString host = QStringLiteral("127.0.0.1"); // 监听地址
    quint16 port = 23332;                       // HTTP 端口（避开常见的 8080）
    quint16 httpsPort = 0;                      // 0 = 不启用 HTTPS
    QString sources;                            // 音源；空 = server 默认 (kugou bodian migu ytdlp)
    bool strict = false;                        // 严格模式

    // 启动参数拼装（不含程序名）。
    // 与上游 server CLI 对齐（v0.29~v0.30 实测 diff 无差异）：
    //   -p 接受 "http[:https]" 复合格式，没有 --https 选项；
    //   -o 只接受合法音源（qq/kugou/kuwo/bodian/migu/joox/youtube/youtubedl/
    //     ytdlp/bilibili/bilivideo/pyncmd），"netease" 是上游不是音源，传了就自检退出。
    // 上游 server v0.29~v0.30 的合法音源（consts.js PROVIDERS）
    static QStringList validSources()
    {
        return { QStringLiteral("qq"), QStringLiteral("kugou"), QStringLiteral("kuwo"),
                 QStringLiteral("bodian"), QStringLiteral("migu"), QStringLiteral("joox"),
                 QStringLiteral("youtube"), QStringLiteral("youtubedl"), QStringLiteral("ytdlp"),
                 QStringLiteral("bilibili"), QStringLiteral("bilivideo"), QStringLiteral("pyncmd") };
    }

    QStringList toArgs() const
    {
        QStringList args;
        args << QStringLiteral("-a") << host;
        args << QStringLiteral("-p")
             << (httpsPort > 0 ? QStringLiteral("%1:%2").arg(port).arg(httpsPort)
                               : QString::number(port));
        if (!sources.isEmpty()) {
            // 过滤非法音源名（旧版本配置可能残留 netease 之类；无效名会导致 server 自检退出）
            const QStringList valid = validSources();
            QStringList picked;
            for (const QString &s : sources.split(QLatin1Char(' '), Qt::SkipEmptyParts))
                if (valid.contains(s) && !picked.contains(s))
                    picked << s;
            if (!picked.isEmpty())
                args << QStringLiteral("-o") << picked;
        }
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
        strict = s->value(QStringLiteral("strict"), strict).toBool();
    }
    void save(QSettings *s) const
    {
        s->setValue(QStringLiteral("host"), host);
        s->setValue(QStringLiteral("port"), port);
        s->setValue(QStringLiteral("httpsPort"), httpsPort);
        s->setValue(QStringLiteral("sources"), sources);
        s->setValue(QStringLiteral("strict"), strict);
    }
};
