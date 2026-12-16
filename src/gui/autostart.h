#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSettings>
#include <QString>

// 开机自启：Windows = HKCU Run；Linux = XDG autostart .desktop。
namespace AutoStart
{
constexpr auto RUN_KEY = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr auto RUN_VALUE = "UNMDesk";

inline QString exePath() { return QCoreApplication::applicationFilePath(); }

// Windows Run 值：路径加双引号，兼容带空格的安装目录；--minimized 让开机自启直接进托盘
inline QString buildWindowsRunValue(const QString &path)
{
    QString escaped = path;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QStringLiteral("\"") + escaped + QStringLiteral("\" --minimized");
}

// Desktop Entry 规范的 Exec 引号与转义（% 是字段码前缀，需要写成 %%）
inline QString desktopExecQuote(const QString &path)
{
    QString escaped;
    escaped.reserve(path.size() + 2);
    for (const QChar ch : path) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('"')
            || ch == QLatin1Char('$') || ch == QLatin1Char('`')) {
            escaped += QLatin1Char('\\');
            escaped += ch;
        } else if (ch == QLatin1Char('%')) {
            escaped += QStringLiteral("%%");
        } else {
            escaped += ch;
        }
    }
    return QStringLiteral("\"") + escaped + QStringLiteral("\"");
}

inline QString buildDesktopEntry(const QString &path)
{
    return QStringLiteral("[Desktop Entry]\n"
                          "Type=Application\n"
                          "Name=UNMDesk\n"
                          "Exec=%1 --minimized\n"
                          "Terminal=false\n"
                          "Hidden=false\n"
                          "X-GNOME-Autostart-enabled=true\n")
        .arg(desktopExecQuote(path));
}

inline QString autostartDir()
{
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.config");
    return QDir(base).filePath(QStringLiteral("autostart"));
}

inline QString desktopFilePath()
{
    return QDir(autostartDir()).filePath(QStringLiteral("unmdesk.desktop"));
}

inline bool enabled()
{
#ifdef Q_OS_WIN
    QSettings s(QLatin1String(RUN_KEY), QSettings::NativeFormat);
    return s.value(QLatin1String(RUN_VALUE)).toString() == buildWindowsRunValue(exePath());
#else
    QFile f(desktopFilePath());
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(f.readAll());
    return text.contains(QStringLiteral("Exec=%1 --minimized\n").arg(desktopExecQuote(exePath())));
#endif
}

// 失败时返回 false，并在 error 中给出原因
inline bool setEnabled(bool on, QString *error = nullptr)
{
    auto fail = [error](const QString &reason) {
        if (error)
            *error = reason;
        return false;
    };
#ifdef Q_OS_WIN
    QSettings s(QLatin1String(RUN_KEY), QSettings::NativeFormat);
    if (on)
        s.setValue(QLatin1String(RUN_VALUE), buildWindowsRunValue(exePath()));
    else
        s.remove(QLatin1String(RUN_VALUE));
    s.sync();
    if (s.status() != QSettings::NoError)
        return fail(QStringLiteral("写入注册表失败（QSettings 状态 %1）").arg(int(s.status())));
    return true;
#else
    const QString path = desktopFilePath();
    if (!on) {
        QFile f(path);
        if (!f.exists())
            return true;
        if (!f.remove())
            return fail(QStringLiteral("删除 %1 失败：%2").arg(path, f.errorString()));
        return true;
    }
    QDir dir;
    if (!dir.mkpath(autostartDir()))
        return fail(QStringLiteral("无法创建目录 %1").arg(autostartDir()));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("无法写入 %1：%2").arg(path, f.errorString()));
    const QByteArray data = buildDesktopEntry(exePath()).toUtf8();
    if (f.write(data) != data.size()) {
        f.cancelWriting();
        return fail(QStringLiteral("写入 %1 失败：%2").arg(path, f.errorString()));
    }
    if (!f.commit())
        return fail(QStringLiteral("保存 %1 失败：%2").arg(path, f.errorString()));
    return true;
#endif
}
} // namespace AutoStart
