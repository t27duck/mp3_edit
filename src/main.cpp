#include "mainwindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[])
{
    // Inside the AppImage, use the XDG desktop portal for file dialogs so KDE and
    // GNOME both get their native pickers. Respect any explicit user choice.
    if (qEnvironmentVariableIsSet("APPIMAGE") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME"))
        qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("mp3edit"));
    QApplication::setApplicationDisplayName(QStringLiteral("MP3 Edit"));
    QApplication::setApplicationVersion(QStringLiteral(MP3EDIT_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mp3edit"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("mp3edit")));

    MainWindow window;
    window.show();
    return app.exec();
}
