#include "ScaleToScreen.h"

#include <QByteArray>
#include <QSettings>
#include <QStandardPaths>
#include <QtGlobal>

#include <xcb/xcb.h>

namespace {

constexpr double MinScale = 0.5;
constexpr double MaxScale = 3.0;

double configuredScale(const QString &appId)
{
    const QString path =
        QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/tvshell.conf");
    QSettings settings(path, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("display"));

    auto read = [&](const QString &key, double fallback) {
        bool ok = false;
        const double value = settings.value(key).toDouble(&ok);
        return ok && value > 0 ? qBound(MinScale, value, MaxScale) : fallback;
    };

    const double globalScale = read(QStringLiteral("scale"), 1.0);
    if (!appId.isEmpty() && settings.contains(appId + QStringLiteral("Scale")))
        return read(appId + QStringLiteral("Scale"), globalScale);
    return globalScale;
}

} // namespace

void useX11InGamescope()
{
    if (qEnvironmentVariableIsSet("GAMESCOPE_WAYLAND_DISPLAY") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "xcb");
}

int screenHeight()
{
    int screenNumber = 0;
    xcb_connection_t *connection = xcb_connect(nullptr, &screenNumber);
    int height = 0;
    if (!xcb_connection_has_error(connection)) {
        xcb_screen_iterator_t screens = xcb_setup_roots_iterator(xcb_get_setup(connection));
        for (int i = 0; i < screenNumber && screens.rem > 0; ++i)
            xcb_screen_next(&screens);
        if (screens.rem > 0)
            height = screens.data->height_in_pixels;
    }
    xcb_disconnect(connection);
    return height;
}

int scaleToScreen(int designHeight, const QString &appId)
{
    const int height = screenHeight();
    if (height <= 0 || designHeight <= 0 || qEnvironmentVariableIsSet("QT_SCALE_FACTOR"))
        return height;
    const double factor = (double(height) / designHeight) * configuredScale(appId);
    if (qAbs(factor - 1.0) > 0.01)
        qputenv("QT_SCALE_FACTOR", QByteArray::number(factor, 'f', 4));
    return height;
}
