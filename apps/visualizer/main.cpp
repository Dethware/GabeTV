// visualizer: the music visualizer, full screen, as a program the shell shows
// (DEVELOPMENT.md). Its files are next to it: presets/, textures/. The viewer's marks on the
// presets are in ~/.local/share/visualizer/marks.json.
//
// `visualizer --check [--limit N]` checks the presets instead, without a window (PresetCheck),
// into ~/.local/share/visualizer/checks.jsonl.

#include "PresetCheck.h"
#include "QuitOnTermination.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(TvShared_AppPlugin)
Q_IMPORT_QML_PLUGIN(TvShared_InputPlugin)

int main(int argc, char *argv[])
{
    // Inside Gaming Mode only X11 windows can be put on screen.
    if (qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "xcb");
    // The window's WM_CLASS, how the shell finds it.
    qputenv("RESOURCE_NAME", "visualizer");

    // projectM draws with OpenGL into Qt Quick's own context: Qt Quick on OpenGL, in the
    // profile projectM is written for.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(format);

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("visualizer"));

    QCommandLineParser options;
    options.addHelpOption();
    const QCommandLineOption check(QStringLiteral("check"), QStringLiteral("Check the presets, without a window."));
    const QCommandLineOption limit(QStringLiteral("limit"), QStringLiteral("Check at most this many."), QStringLiteral("count"));
    const QCommandLineOption results(QStringLiteral("results"), QStringLiteral("The check's results file."), QStringLiteral("file"));
    options.addOptions({check, limit, results});
    options.process(app);

    const QDir folder(QCoreApplication::applicationDirPath());
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    const QString checksFile = data.filePath(QStringLiteral("checks.jsonl"));

    if (options.isSet(check)) {
        // Writes its results line by line: SIGTERM may simply end it.
        return PresetCheck{
            .presetsFolder = folder.filePath(QStringLiteral("presets")),
            .texturesFolder = folder.filePath(QStringLiteral("textures")),
            .results = options.isSet(results) ? options.value(results) : checksFile,
            .limit = options.value(limit).toInt(),
        }.run();
    }

    quitOnTermination(app);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {QStringLiteral("presetsFolder"), folder.filePath(QStringLiteral("presets"))},
        {QStringLiteral("texturesFolder"), folder.filePath(QStringLiteral("textures"))},
        {QStringLiteral("marksFile"), data.filePath(QStringLiteral("marks.json"))},
        {QStringLiteral("checksFile"), checksFile},
    });
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Visualizer", "Main");
    return app.exec();
}
