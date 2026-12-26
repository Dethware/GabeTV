#pragma once

#include "AppSettings.h"
#include "ManagedApp.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

// Discovers installed managed apps from their app.json manifests under ~/apps (and
// ~/apps/*/sites/*), assigns each a gamescope app ID, wires mutual-exclusion playback and
// idle auto-close, and reads the Home tile list ([home] items) and remote shortcut bindings
// ([keys]) from tvshell.conf.
class AppRegistry : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // All discovered managed apps.
    Q_PROPERTY(QList<ManagedApp *> apps READ apps NOTIFY appsChanged)
    // Ordered namespaced entries for Home (e.g. "app:youtube", "steam:620").
    Q_PROPERTY(QStringList homeItems READ homeItems NOTIFY homeItemsChanged)
    // Optional AppSettings instance for configurable closeAfter timeouts.
    Q_PROPERTY(AppSettings *settings READ settings WRITE setSettings NOTIFY settingsChanged)
    // The app currently shown on screen (updated by Main.qml), driving each app's shown state.
    Q_PROPERTY(ManagedApp *shownApp READ shownApp WRITE setShownApp NOTIFY shownAppChanged)
    // The app currently visible and uncovered on screen (shownApp while Active, no menu, claimed).
    Q_PROPERTY(ManagedApp *activeApp READ activeApp WRITE setActiveApp NOTIFY activeAppChanged)
    // The media-controllable app that most recently started playing.
    Q_PROPERTY(ManagedApp *lastPlayed READ lastPlayed NOTIFY lastPlayedChanged)

public:
    explicit AppRegistry(QObject *parent = nullptr);

    QList<ManagedApp *> apps() const { return m_apps; }
    QStringList homeItems() const { return m_homeItems; }

    AppSettings *settings() const { return m_settings; }
    void setSettings(AppSettings *settings);

    ManagedApp *shownApp() const { return m_shownApp; }
    void setShownApp(ManagedApp *app);
    ManagedApp *activeApp() const { return m_activeApp; }
    void setActiveApp(ManagedApp *app);
    ManagedApp *lastPlayed() const { return m_lastPlayed; }

    Q_INVOKABLE ManagedApp *app(const QString &id) const;
    // The app bound to a remote shortcut key ("youtube", "netflix", ...) in [keys], or null.
    Q_INVOKABLE ManagedApp *shortcutApp(const QString &key) const;
    // The target for global Play/Pause: shown media app (playing/paused), any playing media app,
    // or the most recently played paused background app (with fallback to another paused background
    // app). Parked games and non-media apps are excluded.
    Q_INVOKABLE ManagedApp *playPauseTarget(bool frontAppOnScreen) const;

signals:
    void appsChanged();
    void homeItemsChanged();
    void settingsChanged();
    void shownAppChanged();
    void activeAppChanged();
    void lastPlayedChanged();
    void appExited(ManagedApp *app);

private:
    void discover();
    std::pair<ManagedApp *, QString> loadManifest(const QString &path);
    void loadConfig();
    void syncCloseAfter();

    QList<ManagedApp *> m_apps;
    QHash<QString, ManagedApp *> m_byId;
    QStringList m_homeItems;
    QHash<QString, QString> m_shortcuts;
    QPointer<AppSettings> m_settings;
    QPointer<ManagedApp> m_shownApp;
    QPointer<ManagedApp> m_activeApp;
    QPointer<ManagedApp> m_lastPlayed;
};
