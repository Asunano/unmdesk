#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QSystemTrayIcon>

#include "gui/icons.h"
#include "gui/mainwindow.h"
#include "gui/theme.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("UNMDesk"));
    QApplication::setApplicationVersion(QStringLiteral(UNMDESK_VERSION));
    QApplication::setOrganizationName(QStringLiteral("Asunano"));

    // 单实例：避免重复启动后多个 server 争抢同一端口
    QString lockDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (lockDir.isEmpty())
        lockDir = QDir::tempPath();
    // 注意不能用 qHash：Qt 的哈希种子每个进程随机，跨进程不稳定
    const QString userTag = QString::fromLatin1(
        QCryptographicHash::hash(QDir::homePath().toUtf8(), QCryptographicHash::Sha256)
            .toHex()
            .left(12));
    const QString lockName = QStringLiteral("unmdesk-%1.lock").arg(userTag);
    QLockFile lock(QDir(lockDir).filePath(lockName));
    if (!lock.tryLock(100)) {
        QMessageBox::information(nullptr, QStringLiteral("UNMDesk"),
                                 QStringLiteral("UNMDesk 已经在运行，请查看系统托盘中的图标。"));
        return 0;
    }

    Theme::apply(app, Theme::isDark());
    app.setWindowIcon(Icons::appIcon());

    MainWindow win;
    const bool startMinimized = app.arguments().contains(QStringLiteral("--minimized"));
    if (!startMinimized || !QSystemTrayIcon::isSystemTrayAvailable())
        win.show();
    return app.exec();
}
