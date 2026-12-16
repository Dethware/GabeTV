#include "DisplaySettings.h"
#include "ImmichConfig.h"
#include "NetworkAccess.h"
#include "QuitOnTermination.h"
#include "ScaleToScreen.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>
#include <QScreen>

// The shell's modules, one per topic (CMakeLists.txt), linked in as static libraries.
Q_IMPORT_QML_PLUGIN(TvShell_CommonPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_SessionPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_PowerPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_AudioPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_PhotosPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_SteamPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_SwitchPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_AppsPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_YouTubePlugin)
Q_IMPORT_QML_PLUGIN(TvShell_ControllersPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_AssistantPlugin)
Q_IMPORT_QML_PLUGIN(TvShell_WeatherPlugin)
// Shared with the programs the shell shows (../shared).
Q_IMPORT_QML_PLUGIN(TvShared_InputPlugin)
Q_IMPORT_QML_PLUGIN(TvShared_UiPlugin)

namespace {

// The UI is laid out for a screen 1440 pixels high; on any other it is scaled as a whole.
constexpr int DesignHeight = 1440;

} // namespace

int main(int argc, char *argv[])
{
    useX11InGamescope();
    const int startHeight = scaleToScreen(DesignHeight, QStringLiteral("shell"));

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("tvshell"));
    quitOnTermination(app);
    qInfo("output %d pixels high, UI scale %.2f", startHeight, app.devicePixelRatio());

    // The scale can't change while running: on another output resolution, start afresh.
    if (QScreen *screen = app.primaryScreen()) {
        QObject::connect(screen, &QScreen::geometryChanged, &app, [startHeight] {
            const int height = screenHeight();
            if (height > 0 && height != startHeight) {
                qInfo("output is now %d pixels high (was %d): restarting", height, startHeight);
                QCoreApplication::exit(DisplaySettings::RestartExitCode);
            }
        });
    }

    QQmlApplicationEngine engine;
    // The network layer for QML (disk cache), with the Immich API key on requests for the
    // Immich server.
    NetworkAccessManager::addRequestRule(ImmichConfig::requestRule());
    static NetworkAccessManagerFactory networkFactory;
    engine.setNetworkAccessManagerFactory(&networkFactory);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("TvShell", "Main");

    return app.exec();
}
