#include "AppSettings.h"

#include <QSettings>
#include <QStandardPaths>

namespace {

QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/tvshell.conf");
}

QString key(const QString &app)
{
    return QStringLiteral("apps/") + app + QStringLiteral("/closeAfter");
}

// What every web app reads, before its own file.
QString webAppSettingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/apps/webapp.conf");
}

const QString SuspendKey = QStringLiteral("suspendAfter");

} // namespace

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
{
    QSettings s(settingsPath(), QSettings::IniFormat);
    s.beginGroup(QStringLiteral("apps"));
    for (const QString &app : s.childGroups()) {
        bool ok = false;
        const int seconds = s.value(app + QStringLiteral("/closeAfter")).toInt(&ok);
        if (ok && seconds >= 0)
            m_closeAfter.insert(app, seconds);
    }
    s.endGroup();

    QSettings webApps(webAppSettingsPath(), QSettings::IniFormat);
    bool ok = false;
    const int seconds = webApps.value(SuspendKey).toInt(&ok);
    if (ok && seconds >= 0)
        m_webAppSuspendAfter = seconds;
    else
        webApps.setValue(SuspendKey, m_webAppSuspendAfter);
}

void AppSettings::registerApp(const QString &app, int defaultSeconds)
{
    if (app.isEmpty() || defaultSeconds < 0 || m_closeAfter.contains(app))
        return;
    m_closeAfter.insert(app, defaultSeconds);
    emit changed();
}

int AppSettings::closeAfterFor(const QString &app, int defaultSeconds) const
{
    if (m_closeAfter.contains(app))
        return m_closeAfter.value(app).toInt();
    return defaultSeconds;
}

void AppSettings::setWebAppSuspendAfter(int seconds)
{
    if (seconds < 0 || m_webAppSuspendAfter == seconds)
        return;
    m_webAppSuspendAfter = seconds;
    QSettings webApps(webAppSettingsPath(), QSettings::IniFormat);
    webApps.setValue(SuspendKey, seconds);
    emit changed();
}

void AppSettings::setCloseAfter(const QString &app, int seconds)
{
    if (app.isEmpty() || seconds < 0)
        return;
    if (m_closeAfter.contains(app) && m_closeAfter.value(app).toInt() == seconds)
        return;
    m_closeAfter.insert(app, seconds);
    QSettings s(settingsPath(), QSettings::IniFormat);
    s.setValue(key(app), seconds);
    emit changed();
}
