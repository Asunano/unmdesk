#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>

// 开机自启：Windows = HKCU Run；Linux = XDG autostart .desktop。
namespace AutoStart
{
constexpr auto RUN_KEY = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";

inline QString exePath() { return QCoreApplication::applicationFilePath(); }

inline bool enabled()
{
#ifdef Q_OS_WIN
    QSettings s(QLatin1String(RUN_KEY), QSettings::NativeFormat);
    return s.contains(QStringLiteral("UNMDesk"));
#else
    return QFile::exists(QDir::homePath() + QStringLiteral("/.config/autostart/unmdesk.desktop"));
#endif
}

inline void setEnabled(bool on)
{
#ifdef Q_OS_WIN
    QSettings s(QLatin1String(RUN_KEY), QSettings::NativeFormat);
    if (on)
        s.setValue(QStringLiteral("UNMDesk"), QLatin1String("\"") + exePath() + QLatin1String("\""));
    else
        s.remove(QStringLiteral("UNMDesk"));
#else
    const QString dir = QDir::homePath() + QStringLiteral("/.config/autostart");
    QDir().mkpath(dir);
    const QString f = dir + QStringLiteral("/unmdesk.desktop");
    if (on) {
        QFile df(f);
        if (df.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            df.write(QString(QStringLiteral(
                          "[Desktop Entry]\nType=Application\nExec=%1\nHidden=false\n"
                          "X-GNOME-Autostart-enabled=true\nName=UNMDesk\n"))
                         .arg(exePath())
                         .toUtf8());
        }
    } else {
        QFile::remove(f);
    }
#endif
}
} // namespace AutoStart
