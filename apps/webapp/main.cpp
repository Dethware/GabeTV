// webapp <site folder>: one website full screen, as a program of its own (DEVELOPMENT.md).

#include "MediaKind.h"
#include "QuitOnTermination.h"
#include "ScaleToScreen.h"
#include "Site.h"
#include "SiteSettings.h"

#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQml/QQmlExtensionPlugin>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

Q_IMPORT_QML_PLUGIN(TvShared_AppPlugin)
Q_IMPORT_QML_PLUGIN(TvShared_InputPlugin)

namespace {

// Sizes are for a screen 1440 pixels high, as in the shell (shell/main.cpp): the page sees
// the same CSS size it saw when it was the shell's page.
constexpr int DesignHeight = 1440;

} // namespace

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "usage: webapp <site folder>\n");
        return 2;
    }
    const QString folder = QString::fromLocal8Bit(argv[argc - 1]);
    const QString name = QDir(folder).dirName();

    useX11InGamescope();
    // The window's WM_CLASS, how the shell finds it: both parts webapp-<name>.
    qputenv("RESOURCE_NAME", ("webapp-" + name).toLocal8Bit());
    scaleToScreen(DesignHeight, name);

    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("webapp-") + name);
    // A normal quit on SIGTERM, so the profile is written out.
    quitOnTermination(app);

    Site site(folder);
    if (!site.error().isEmpty()) {
        qCritical("%s", qPrintable(site.error()));
        return 1;
    }
    SiteSettings settings(name);
    MediaKind mediaKind(name);
    qInfo("%s from %s", qPrintable(site.title()), qPrintable(site.url()));

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {QStringLiteral("site"), QVariant::fromValue(&site)},
        {QStringLiteral("settings"), QVariant::fromValue(&settings)},
        {QStringLiteral("mediaKind"), QVariant::fromValue(&mediaKind)},
    });
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WebApp", "Main");
    return app.exec();
}
