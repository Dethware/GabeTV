#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

// What tvlink tells the TV when it registers. Unsigned: the manifest that open-source
// clients send, signed in 2014 for com.lge.test, is refused by current firmware
// ("blacklisted certificate detected"), and LG's own apps carry no other local signature
// (docs/gabecube-findings.md). Without a signature the TV grants the basic permissions
// whatever is asked, so this asks for exactly those: the list open-source clients use
// outside the signed part.
inline QJsonObject registrationManifest()
{
    static const QStringList permissions = {
        QStringLiteral("LAUNCH"),
        QStringLiteral("LAUNCH_WEBAPP"),
        QStringLiteral("APP_TO_APP"),
        QStringLiteral("CLOSE"),
        QStringLiteral("TEST_OPEN"),
        QStringLiteral("TEST_PROTECTED"),
        QStringLiteral("CONTROL_AUDIO"),
        QStringLiteral("CONTROL_DISPLAY"),
        QStringLiteral("CONTROL_INPUT_JOYSTICK"),
        QStringLiteral("CONTROL_INPUT_MEDIA_RECORDING"),
        QStringLiteral("CONTROL_INPUT_MEDIA_PLAYBACK"),
        QStringLiteral("CONTROL_INPUT_TV"),
        QStringLiteral("CONTROL_POWER"),
        QStringLiteral("CONTROL_TV_SCREEN"),
        QStringLiteral("READ_APP_STATUS"),
        QStringLiteral("READ_CURRENT_CHANNEL"),
        QStringLiteral("READ_INPUT_DEVICE_LIST"),
        QStringLiteral("READ_NETWORK_STATE"),
        QStringLiteral("READ_RUNNING_APPS"),
        QStringLiteral("READ_TV_CHANNEL_LIST"),
        QStringLiteral("WRITE_NOTIFICATION_TOAST"),
        QStringLiteral("READ_POWER_STATE"),
        QStringLiteral("READ_COUNTRY_INFO"),
        QStringLiteral("CONTROL_INPUT_TEXT"),
        QStringLiteral("CONTROL_MOUSE_AND_KEYBOARD"),
        QStringLiteral("READ_INSTALLED_APPS"),
        QStringLiteral("READ_SETTINGS"),
    };
    return QJsonObject{
        {QStringLiteral("manifestVersion"), 1},
        {QStringLiteral("appVersion"), QStringLiteral("1.1")},
        {QStringLiteral("permissions"), QJsonArray::fromStringList(permissions)},
    };
}
