#pragma once

#include <QSettings>
#include <QString>
#include <QStringList>

// UnblockNeteaseMusic server 的参数模型（与 server 的 CLI 参数一一映射）。
// 后续上游加参数时在此扩展 + toArgs() 同步。
struct ServerConfig
{
    static constexpr quint16 kDefaultPort = 23332;
    static constexpr quint16 kDefaultHttpsPort = 23333;

    QString host = QStringLiteral("127.0.0.1"); // 监听地址
    quint16 port = kDefaultPort;                // HTTP 端口（避开常见的 8080）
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

    // 按任意空白切分（空格/Tab/换行均可）
    static QStringList splitTokens(const QString &text)
    {
        QStringList tokens;
        QString cur;
        cur.reserve(text.size());
        for (const QChar ch : text) {
            if (ch.isSpace()) {
                if (!cur.isEmpty()) {
                    tokens << cur;
                    cur.clear();
                }
            } else {
                cur += ch;
            }
        }
        if (!cur.isEmpty())
            tokens << cur;
        return tokens;
    }

    // 规范化后的合法音源：转小写、去重、保持用户顺序；非法项丢弃
    QStringList parsedSources() const
    {
        const QStringList valid = validSources();
        QStringList picked;
        for (const QString &raw : splitTokens(sources)) {
            const QString s = raw.toLower();
            if (valid.contains(s) && !picked.contains(s))
                picked << s;
        }
        return picked;
    }

    // 用户输入里无法识别的音源（用于保存前校验提示）
    QStringList invalidSources() const
    {
        const QStringList valid = validSources();
        QStringList bad;
        for (const QString &raw : splitTokens(sources)) {
            if (!valid.contains(raw.toLower()) && !bad.contains(raw))
                bad << raw;
        }
        return bad;
    }

    QString normalizedSources() const { return parsedSources().join(QLatin1Char(' ')); }

    static bool isValidHostValue(const QString &raw)
    {
        const QString h = raw.trimmed();
        if (h.isEmpty() || h.startsWith(QLatin1Char('-')))
            return false;
        for (const QChar ch : h) {
            const ushort u = ch.unicode();
            const bool ok = (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z')
                            || (u >= '0' && u <= '9') || ch == QLatin1Char('.')
                            || ch == QLatin1Char(':') || ch == QLatin1Char('-')
                            || ch == QLatin1Char('_') || ch == QLatin1Char('%');
            if (!ok)
                return false;
        }
        return true;
    }

    static bool isLoopbackHostName(const QString &raw)
    {
        QString h = raw.trimmed().toLower();
        if (h.startsWith(QLatin1Char('[')) && h.endsWith(QLatin1Char(']')))
            h = h.mid(1, h.size() - 2);
        return h == QStringLiteral("localhost") || h == QStringLiteral("::1")
               || h.startsWith(QStringLiteral("127."));
    }
    bool isLoopbackHost() const { return isLoopbackHostName(host); }

    static bool isWildcardHostName(const QString &raw)
    {
        const QString h = raw.trimmed().toLower();
        return h == QStringLiteral("0.0.0.0") || h == QStringLiteral("::")
               || h == QStringLiteral("[::]");
    }
    bool isWildcardHost() const { return isWildcardHostName(host); }

    // 返回空串 = 合法；否则为给用户看的错误说明
    QString validate() const
    {
        if (!isValidHostValue(host))
            return QStringLiteral("监听地址无效：不能为空、不能以 '-' 开头，只能包含字母、数字及 . : - _ %（IPv6 直接填 ::1，不要加方括号）");
        if (port == 0)
            return QStringLiteral("HTTP 端口必须在 1–65535 之间");
        if (httpsPort != 0 && httpsPort == port)
            return QStringLiteral("HTTP 端口与 HTTPS 端口不能相同（当前均为 %1）").arg(port);
        const QStringList bad = invalidSources();
        if (!bad.isEmpty())
            return QStringLiteral("无效的音源：%1\n可选音源：%2")
                .arg(bad.join(QStringLiteral(", ")), validSources().join(QLatin1Char(' ')));
        return QString();
    }

    QStringList toArgs() const
    {
        QStringList args;
        const QString safeHost = host.trimmed().isEmpty() ? QStringLiteral("127.0.0.1") : host.trimmed();
        args << QStringLiteral("-a") << safeHost;
        args << QStringLiteral("-p")
             << (httpsPort > 0 ? QStringLiteral("%1:%2").arg(port).arg(httpsPort)
                               : QString::number(port));
        const QStringList picked = parsedSources();
        if (!picked.isEmpty())
            args << QStringLiteral("-o") << picked;
        if (strict)
            args << QStringLiteral("--strict");
        return args;
    }

    // 持久化（QSettings，组织/应用名在 main 里设置）。读取时对旧/坏数据做清洗。
    void load(QSettings *s)
    {
        const QString rawHost = s->value(QStringLiteral("host"), host).toString().trimmed();
        host = isValidHostValue(rawHost) ? rawHost : QStringLiteral("127.0.0.1");

        bool ok = false;
        const uint p = s->value(QStringLiteral("port"), port).toUInt(&ok);
        port = (ok && p >= 1 && p <= 65535) ? quint16(p) : kDefaultPort;

        ok = false;
        const uint hp = s->value(QStringLiteral("httpsPort"), httpsPort).toUInt(&ok);
        httpsPort = (ok && hp <= 65535) ? quint16(hp) : quint16(0);
        if (httpsPort == port)
            httpsPort = 0; // 旧配置里端口冲突时禁用 HTTPS，避免 server 启动即失败

        sources = s->value(QStringLiteral("sources"), sources).toString();
        sources = normalizedSources(); // 清掉旧配置残留的 netease 等非法项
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
