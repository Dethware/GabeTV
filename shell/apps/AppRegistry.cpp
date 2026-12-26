#include "AppRegistry.h"

#include "AppSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

Q_LOGGING_CATEGORY(lcRegistry, "tvshell.apps")

namespace {

// First gamescope app ID for managed apps (0x7E000001 is the shell itself, BaseLayer::AppId).
constexpr quint32 FirstManagedAppId = 0x7E000002u;

QString appsRoot()
{
    const QString env = qEnvironmentVariable("TVSHELL_APPS_DIR");
    return env.isEmpty() ? QDir::homePath() + QStringLiteral("/apps") : env;
}

QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/tvshell.conf");
}

// Resolves an icon path from a manifest: "~/" expands to home, relative paths are relative to
// the manifest's folder.
QUrl resolveIcon(const QDir &manifestDir, const QString &icon)
{
    if (icon.isEmpty())
        return {};
    if (icon.startsWith(QLatin1String("~/")))
        return QUrl::fromLocalFile(QDir::homePath() + icon.mid(1));
    return QUrl::fromLocalFile(manifestDir.absoluteFilePath(icon));
}

QString stripAppNamespace(const QString &value)
{
    const QString trimmed = value.trimmed();
    return trimmed.startsWith(QLatin1String("app:")) ? trimmed.mid(4) : trimmed;
}

} // namespace

AppRegistry::AppRegistry(QObject *parent)
    : QObject(parent)
{
    discover();
    loadConfig();
}

void AppRegistry::discover()
{
    const QDir root(appsRoot());
    QStringList manifests;
    if (root.exists()) {
        const QFileInfoList folders = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &folder : folders) {
            const QDir dir(folder.absoluteFilePath());
            if (dir.exists(QStringLiteral("app.json")))
                manifests << dir.filePath(QStringLiteral("app.json"));
            const QDir sites(dir.filePath(QStringLiteral("sites")));
            if (sites.exists()) {
                const QFileInfoList siteFolders = sites.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
                for (const QFileInfo &site : siteFolders) {
                    const QDir siteDir(site.absoluteFilePath());
                    if (siteDir.exists(QStringLiteral("app.json")))
                        manifests << siteDir.filePath(QStringLiteral("app.json"));
                }
            }
        }
    }

    QList<std::pair<ManagedApp *, QString>> loaded;
    for (const QString &path : std::as_const(manifests)) {
        auto entry = loadManifest(path);
        if (entry.first)
            loaded.append(entry);
    }

    std::sort(loaded.begin(), loaded.end(), [](const auto &a, const auto &b) {
        return a.first->id() < b.first->id();
    });
    // Assign deterministic gamescope IDs in sorted ID order before watching units.
    quint32 nextAppId = FirstManagedAppId;
    for (const auto &[app, unit] : std::as_const(loaded)) {
        app->setAppId(nextAppId++);
        app->setUnit(unit);
        m_apps.append(app);
    }

    qCInfo(lcRegistry) << "discovered" << m_apps.size() << "apps in" << root.absolutePath();
}

std::pair<ManagedApp *, QString> AppRegistry::loadManifest(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcRegistry) << "cannot read" << path << ":" << file.errorString();
        return {nullptr, {}};
    }
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) {
        qCWarning(lcRegistry) << "invalid manifest" << path << ":" << error.errorString();
        return {nullptr, {}};
    }
    const QJsonObject obj = doc.object();
    const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
    const QString unit = obj.value(QStringLiteral("unit")).toString().trimmed();
    const QString windowClass = obj.value(QStringLiteral("windowClass")).toString().trimmed();
    if (id.isEmpty() || unit.isEmpty() || windowClass.isEmpty()) {
        qCWarning(lcRegistry) << "manifest" << path << "missing required id, unit, or windowClass";
        return {nullptr, {}};
    }
    if (m_byId.contains(id)) {
        qCWarning(lcRegistry) << "duplicate app id" << id << "in" << path;
        return {nullptr, {}};
    }

    auto *app = new ManagedApp(this);
    app->setId(id);
    const QString name = obj.value(QStringLiteral("name")).toString();
    app->setName(name.isEmpty() ? id : name);

    const QDir manifestDir = QFileInfo(path).dir();
    const QString icon = obj.value(QStringLiteral("icon")).toString();
    if (!icon.isEmpty())
        app->setIcon(resolveIcon(manifestDir, icon));
    const QString switchGame = obj.value(QStringLiteral("switchGame")).toString();
    if (!switchGame.isEmpty())
        app->setSwitchGame(switchGame);

    app->setCoverIcon(obj.value(QStringLiteral("iconStyle")).toString() == QLatin1String("cover"));
    app->setWindowClass(windowClass);
    app->setAllWindows(obj.value(QStringLiteral("allWindows")).toBool(false));
    app->setAlwaysResume(obj.value(QStringLiteral("alwaysResume")).toBool(false));
    app->setAudioOnly(obj.value(QStringLiteral("audioOnly")).toBool(false));
    app->setReturnToOrigin(obj.value(QStringLiteral("returnToOrigin")).toBool(false));
    app->setVoiceSearch(obj.value(QStringLiteral("voiceSearch")).toBool(false));
    app->setNowPlayingBar(obj.value(QStringLiteral("nowPlayingBar")).toBool(false));
    app->setWatchesPlayback(obj.value(QStringLiteral("watchesPlayback")).toBool(false));
    app->setConfirmBeforeGame(obj.value(QStringLiteral("confirmBeforeGame")).toBool(false));
    app->setFreezeWhenHidden(obj.value(QStringLiteral("freezeWhenHidden")).toBool(false));

    const QJsonValue closeAfterVal = obj.value(QStringLiteral("closeAfter"));
    const int defaultCloseAfter = closeAfterVal.isDouble() ? closeAfterVal.toInt(-1) : -1;
    app->setDefaultCloseAfter(defaultCloseAfter);
    app->setCloseAfter(defaultCloseAfter);
    app->setCloseAfterConfigurable(obj.value(QStringLiteral("closeAfterConfigurable")).toBool(false));
    app->setCloseAfterLabel(obj.value(QStringLiteral("closeAfterLabel")).toString());

    const QString mprisName = obj.value(QStringLiteral("mprisName")).toString();
    if (!mprisName.isEmpty())
        app->setMprisName(mprisName);
    const QString mediaKindName = obj.value(QStringLiteral("mediaKindName")).toString();
    if (!mediaKindName.isEmpty())
        app->setMediaKindName(mediaKindName);

    const bool defaultMediaControls = !mprisName.isEmpty() && !app->alwaysResume();
    app->setMediaControls(obj.value(QStringLiteral("mediaControls")).toBool(defaultMediaControls));

    // One thing plays at a time: when an app starts playing, pause any other playing app,
    // and remember it as the most recently played media app.
    connect(app, &ManagedApp::playingChanged, this, [this, app] {
        if (!app->playing())
            return;
        if (app->mediaControls() && m_lastPlayed != app) {
            m_lastPlayed = app;
            emit lastPlayedChanged();
        }
        for (ManagedApp *other : std::as_const(m_apps)) {
            if (other != app && other->playing())
                other->pause();
        }
    });
    connect(app, &ManagedApp::exited, this, [this, app] { emit appExited(app); });

    m_byId.insert(id, app);
    qCInfo(lcRegistry) << "loaded" << id << "(" << app->name() << ") from" << path;
    return {app, unit};
}

void AppRegistry::loadConfig()
{
    QSettings settings(configPath(), QSettings::IniFormat);

    // Home tile order: namespaced entries ("app:youtube", "steam:620", ...).
    // When not configured, fall back to all discovered apps in a stable default order.
    QStringList items;
    if (settings.contains(QStringLiteral("home/items"))) {
        for (const QString &raw : settings.value(QStringLiteral("home/items")).toStringList()) {
            const QString entry = raw.trimmed();
            if (!entry.isEmpty())
                items << entry;
        }
    } else {
        const QStringList preferred = {QStringLiteral("youtube"), QStringLiteral("jellyfin"),
                                       QStringLiteral("ringfit"), QStringLiteral("visualizer"),
                                       QStringLiteral("music")};
        for (const QString &id : preferred) {
            if (m_byId.contains(id))
                items << (QStringLiteral("app:") + id);
        }
        for (const ManagedApp *app : std::as_const(m_apps)) {
            if (!preferred.contains(app->id()))
                items << (QStringLiteral("app:") + app->id());
        }
    }
    m_homeItems = items;
    qCInfo(lcRegistry) << "home items:" << m_homeItems;

    // Remote shortcut keys -> app IDs. Defaults match the Google TV remote's keys and can
    // be overridden or cleared in [keys].
    m_shortcuts = {
        {QStringLiteral("youtube"), QStringLiteral("youtube")},
        {QStringLiteral("netflix"), QStringLiteral("jellyfin")},
    };
    settings.beginGroup(QStringLiteral("keys"));
    for (const QString &key : settings.childKeys()) {
        const QString target = stripAppNamespace(settings.value(key).toString());
        if (target.isEmpty())
            m_shortcuts.remove(key);
        else
            m_shortcuts.insert(key, target);
    }
    settings.endGroup();
}

void AppRegistry::setSettings(AppSettings *settings)
{
    if (m_settings == settings)
        return;
    if (m_settings)
        disconnect(m_settings, nullptr, this, nullptr);
    m_settings = settings;
    if (m_settings) {
        for (ManagedApp *app : std::as_const(m_apps)) {
            if (app->closeAfterConfigurable())
                m_settings->registerApp(app->id(), qMax(0, app->defaultCloseAfter()));
        }
        connect(m_settings, &AppSettings::changed, this, &AppRegistry::syncCloseAfter);
        syncCloseAfter();
    }
    emit settingsChanged();
}

void AppRegistry::syncCloseAfter()
{
    if (!m_settings)
        return;
    for (ManagedApp *app : std::as_const(m_apps)) {
        if (app->closeAfterConfigurable())
            app->setCloseAfter(m_settings->closeAfterFor(app->id(), qMax(0, app->defaultCloseAfter())));
    }
}

void AppRegistry::setShownApp(ManagedApp *app)
{
    if (m_shownApp == app)
        return;
    if (m_shownApp)
        m_shownApp->setShown(false);
    m_shownApp = app;
    if (m_shownApp)
        m_shownApp->setShown(true);
    emit shownAppChanged();
}

void AppRegistry::setActiveApp(ManagedApp *app)
{
    if (m_activeApp == app)
        return;
    if (m_activeApp)
        m_activeApp->setActive(false);
    m_activeApp = app;
    if (m_activeApp) {
        // A game without MPRIS won't emit playingChanged; pause other playback when it takes
        // the screen so background music doesn't play over it.
        if (m_activeApp->freezeWhenHidden()) {
            for (ManagedApp *other : std::as_const(m_apps)) {
                if (other != m_activeApp && other->playing())
                    other->pause();
            }
        }
        m_activeApp->setActive(true);
    }
    emit activeAppChanged();
}

ManagedApp *AppRegistry::app(const QString &id) const
{
    return m_byId.value(id, nullptr);
}

ManagedApp *AppRegistry::shortcutApp(const QString &key) const
{
    const QString id = m_shortcuts.value(key);
    return id.isEmpty() ? nullptr : app(id);
}

ManagedApp *AppRegistry::playPauseTarget(bool frontAppOnScreen) const
{
    if (frontAppOnScreen && m_shownApp && m_shownApp->running() && m_shownApp->mediaControls()
        && (m_shownApp->playing() || m_shownApp->paused())) {
        return m_shownApp;
    }
    for (ManagedApp *app : std::as_const(m_apps)) {
        if (app->mediaControls() && app->running() && app->playing())
            return app;
    }
    if (m_lastPlayed && m_lastPlayed->mediaControls() && m_lastPlayed->running()
        && m_lastPlayed->background() && m_lastPlayed->paused()) {
        return m_lastPlayed;
    }
    ManagedApp *firstMatch = nullptr;
    for (ManagedApp *app : std::as_const(m_apps)) {
        if (!app->mediaControls() || !app->running() || !app->background() || !app->paused())
            continue;
        if (!app->title().isEmpty())
            return app;
        if (!firstMatch)
            firstMatch = app;
    }
    return firstMatch;
}
