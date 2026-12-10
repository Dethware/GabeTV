// music: the TV's music player, playing from Navidrome, as a program the shell shows
// (DEVELOPMENT.md). Where Navidrome is and as whom: ~/.config/music/navidrome.conf.

#include "Library.h"
#include "Mpris.h"
#include "NavidromeClient.h"
#include "NavidromeConfig.h"
#include "Player.h"
#include "QuitOnTermination.h"
#include "ScaleToScreen.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>

#include <clocale>

Q_IMPORT_QML_PLUGIN(TvShared_AppPlugin)
Q_IMPORT_QML_PLUGIN(TvShared_InputPlugin)

int main(int argc, char *argv[])
{
    // Inside Gaming Mode only X11 windows can be put on screen.
    if (qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "xcb");
    // The window's WM_CLASS, how the shell finds it.
    qputenv("RESOURCE_NAME", "music");
    // Sizes in QML are for a screen 1080 pixels high: 2.0 on the TV's 4K.
    const int screenHeight = scaleToScreen(1080);

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("music"));
    qInfo("screen %d pixels high, UI scale %.2f", screenHeight, app.devicePixelRatio());
    // libmpv needs the C numeric locale, which Qt has just set from the environment.
    std::setlocale(LC_NUMERIC, "C");

    quitOnTermination(app);

    const NavidromeConfig config = NavidromeConfig::load();
    if (!config.isComplete())
        qWarning("%s is missing or incomplete", qPrintable(NavidromeConfig::path()));

    NavidromeClient client(config);
    Library library(&client);
    Player player(&client);
    Mpris mpris(&player);
    if (!mpris.start())
        qWarning("no MPRIS player: the shell won't see what plays");
    if (client.configured())
        player.restoreQueue();

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {QStringLiteral("client"), QVariant::fromValue(&client)},
        {QStringLiteral("library"), QVariant::fromValue(&library)},
        {QStringLiteral("player"), QVariant::fromValue(&player)},
    });
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Music", "Main");
    return app.exec();
}
