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

    // Embedded icon so the window has one even when mp3edit isn't installed in the
    // system icon theme (always the case for the AppImage). An installed theme icon wins.
    QIcon embedded;
    for (int size : {16, 22, 24, 32, 48, 64, 128, 256})
        embedded.addFile(QStringLiteral(":/icons/mp3edit-%1.png").arg(size), QSize(size, size));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("mp3edit"), embedded));

    MainWindow window;
    window.show();
    return app.exec();
}
