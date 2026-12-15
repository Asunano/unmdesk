#include <QApplication>

#include "gui/icons.h"
#include "gui/mainwindow.h"
#include "gui/theme.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("UNMDesk"));
    QApplication::setApplicationVersion(QStringLiteral(UNMDESK_VERSION));
    QApplication::setOrganizationName(QStringLiteral("Asunano"));

    Theme::apply(app, Theme::isDark());
    app.setWindowIcon(Icons::appIcon());

    MainWindow win;
    win.show();
    return app.exec();
}
