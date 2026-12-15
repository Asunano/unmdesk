#include <QApplication>
#include <QSettings>

#include "core/config.h"
#include "core/servermanager.h"
#include "gui/mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("UNMDesk"));
    QApplication::setApplicationVersion(QStringLiteral(UNMDESK_VERSION));
    QApplication::setOrganizationName(QStringLiteral("Asunano"));

    MainWindow win;
    win.show();
    return app.exec();
}
