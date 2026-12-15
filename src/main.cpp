#include <QApplication>
#include <QCoreApplication>
#include <QDir>

#include "core/config.h"
#include "core/servermanager.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("UNMDesk"));
    QApplication::setApplicationVersion(QStringLiteral(UNMDESK_VERSION));
    QApplication::setOrganizationName(QStringLiteral("Asunano"));

    // M0 冒烟：核心层可直接跑通（GUI 窗体 M1 接入）
    ServerConfig cfg;
    ServerManager mgr;
    QObject::connect(&mgr, &ServerManager::log,
                     [](const QString &l) { qInfo("%s", qUtf8Printable(l)); });

    const bool headless = QCoreApplication::arguments().contains(QStringLiteral("--smoke"));
    if (headless) {
        mgr.start();
        return 0; // 冒烟模式只验证定位/启动路径不阻塞事件循环之外
    }
    return app.exec();
}
