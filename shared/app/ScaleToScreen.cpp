#include "ScaleToScreen.h"

#include <QByteArray>
#include <QtGlobal>

#include <xcb/xcb.h>

namespace {

// The X screen's height, before Qt is there to ask.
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

} // namespace

int scaleToScreen(int designHeight)
{
    const int height = screenHeight();
    if (height <= 0 || designHeight <= 0 || qEnvironmentVariableIsSet("QT_SCALE_FACTOR"))
        return height;
    const double factor = double(height) / designHeight;
    if (qAbs(factor - 1.0) > 0.01)
        qputenv("QT_SCALE_FACTOR", QByteArray::number(factor, 'f', 4));
    return height;
}
