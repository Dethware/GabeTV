#pragma once

#include <QDBusObjectPath>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <xcb/xcb.h>

class SwitchGame;

// A program the shell starts itself and shows by handing it the screen (Jellyfin Desktop,
// Eden, a web app such as YouTube, the visualizer, the music player).
//
// Each installed app is described by an app.json manifest discovered by AppRegistry.
// The program runs as its own systemd user service, so it survives a restart of the shell;
// this class starts and stops that service, and picks a running one up again when the shell
// starts. Once the program's window exists it is tagged with the app's gamescope ID
// (STEAM_GAME), after which BaseLayer can put it on screen (BaseLayer::frontApp).
//
// What the program plays is followed over MPRIS, which is also how it is paused. Its player
// is the MPRIS name with the given prefix whose owner runs in the app's unit: several
// programs may share a prefix (every web app's is Chromium's, ending in its process ID).
class ManagedApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Manifest identity and presentation.
    Q_PROPERTY(QString id READ id WRITE setId NOTIFY manifestChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY manifestChanged)
    Q_PROPERTY(QUrl icon READ icon WRITE setIcon NOTIFY iconChanged)
    // True when the icon fills the tile's square (cover art / screenshot); false for a logo
    // centered on the lighter square.
    Q_PROPERTY(bool coverIcon READ coverIcon WRITE setCoverIcon NOTIFY manifestChanged)
    // Leaving via the app's own LeaveApp returns to where it was opened from (shell page,
    // Steam or a game).
    Q_PROPERTY(bool returnToOrigin READ returnToOrigin WRITE setReturnToOrigin NOTIFY manifestChanged)
    // A web app that searches for what is said into the remote while it is on screen
    // (apps/webapp, VoiceSearch).
    Q_PROPERTY(bool voiceSearch READ voiceSearch WRITE setVoiceSearch NOTIFY manifestChanged)
    // May show in the shell's top bar when not on screen.
    Q_PROPERTY(bool nowPlayingBar READ nowPlayingBar WRITE setNowPlayingBar NOTIFY manifestChanged)
    // Counts as foreground watching while on screen and any other app is playing (visualizer).
    Q_PROPERTY(bool watchesPlayback READ watchesPlayback WRITE setWatchesPlayback NOTIFY manifestChanged)
    // Ask before starting a Steam game while this app is running (parked Switch game).
    Q_PROPERTY(bool confirmBeforeGame READ confirmBeforeGame WRITE setConfirmBeforeGame NOTIFY manifestChanged)
    // Freeze the service's cgroup whenever the app is not actively on screen (games without MPRIS).
    Q_PROPERTY(bool freezeWhenHidden READ freezeWhenHidden WRITE setFreezeWhenHidden NOTIFY manifestChanged)
    // Eligible for global Play/Pause control (defaults to having MPRIS and not being a parked game).
    Q_PROPERTY(bool mediaControls READ mediaControls WRITE setMediaControls NOTIFY manifestChanged)
    // Default idle close timeout in seconds (-1 = never, 0 = stays loaded by default).
    Q_PROPERTY(int defaultCloseAfter READ defaultCloseAfter WRITE setDefaultCloseAfter NOTIFY manifestChanged)
    Q_PROPERTY(bool closeAfterConfigurable READ closeAfterConfigurable WRITE setCloseAfterConfigurable NOTIFY manifestChanged)
    Q_PROPERTY(QString closeAfterLabel READ closeAfterLabel WRITE setCloseAfterLabel NOTIFY manifestChanged)

    // The systemd user unit, e.g. "jellyfin-desktop.service".
    Q_PROPERTY(QString unit READ unit WRITE setUnit NOTIFY unitChanged)
    // The class of its main window (WM_CLASS), e.g. "jellyfin-desktop": how the window is found.
    Q_PROPERTY(QString windowClass READ windowClass WRITE setWindowClass NOTIFY windowClassChanged)
    // The gamescope app ID its window gets: one of BaseLayer's own IDs (BaseLayer::isOurs).
    Q_PROPERTY(quint32 appId READ appId WRITE setAppId NOTIFY appIdChanged)
    // The start of its MPRIS bus name, e.g. "org.mpris.MediaPlayer2.JellyfinDesktop" (the
    // program appends its profile).
    Q_PROPERTY(QString mprisName READ mprisName WRITE setMprisName NOTIFY mprisNameChanged)
    // A web app's own bus name (apps/webapp, MediaKind), e.g. "local.webapp.youtube": whether
    // what it plays keeps playing when left. Empty for other programs: they pause, unless
    // they are audioOnly.
    Q_PROPERTY(QString mediaKindName READ mediaKindName WRITE setMediaKindName NOTIFY mediaKindNameChanged)
    // Everything it plays is sound (the music player): it is always background and coverOnly.
    Q_PROPERTY(bool audioOnly READ audioOnly WRITE setAudioOnly NOTIFY mediaKindChanged)
    Q_PROPERTY(bool allWindows READ allWindows WRITE setAllWindows NOTIFY allWindowsChanged)
    // resume() continues it whatever paused it (a parked game: only the shell pauses it).
    Q_PROPERTY(bool alwaysResume READ alwaysResume WRITE setAlwaysResume NOTIFY alwaysResumeChanged)

    // Whether the shell currently shows this app on screen.
    Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged)
    // Whether the app is actively on screen (shown and not covered by the menu, idle or Steam).
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // Effective idle close timeout in seconds (<= 0 disables auto-close).
    Q_PROPERTY(int closeAfter READ closeAfter WRITE setCloseAfter NOTIFY closeAfterChanged)

    // The service is active (or starting).
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    // The service's cgroup is frozen while hidden.
    Q_PROPERTY(bool frozen READ frozen NOTIFY frozenChanged)
    // Its window exists and carries the app ID: it can be shown.
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    // It is playing something right now (MPRIS PlaybackStatus "Playing").
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    // It has something loaded and paused (MPRIS PlaybackStatus "Paused").
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    // What it plays or last played (MPRIS Metadata), "" if it doesn't say.
    Q_PROPERTY(QString title READ title NOTIFY metadataChanged)
    Q_PROPERTY(QString artist READ artist NOTIFY metadataChanged)
    // What it has loaded keeps playing when the app is left (music, say; the web app decides
    // from the Settings), and shows only a cover (nothing on screen worth keeping it awake
    // for). From mediaKindName, or audioOnly.
    Q_PROPERTY(bool background READ background NOTIFY mediaKindChanged)
    Q_PROPERTY(bool coverOnly READ coverOnly NOTIFY mediaKindChanged)
    // Leaving it paused it (pauseWhileAway), and it hasn't played since: opening it continues.
    Q_PROPERTY(bool pausedWhileAway READ pausedWhileAway NOTIFY pausedWhileAwayChanged)

public:
    explicit ManagedApp(QObject *parent = nullptr);
    ~ManagedApp() override;

    QString id() const { return m_id; }
    void setId(const QString &id);
    QString name() const;
    void setName(const QString &name);
    QUrl icon() const;
    void setIcon(const QUrl &icon);
    void setSwitchGame(const QString &file);
    bool coverIcon() const { return m_coverIcon; }
    void setCoverIcon(bool cover);
    bool returnToOrigin() const { return m_returnToOrigin; }
    void setReturnToOrigin(bool value);
    bool voiceSearch() const { return m_voiceSearch; }
    void setVoiceSearch(bool value);
    bool nowPlayingBar() const { return m_nowPlayingBar; }
    void setNowPlayingBar(bool value);
    bool watchesPlayback() const { return m_watchesPlayback; }
    void setWatchesPlayback(bool value);
    bool confirmBeforeGame() const { return m_confirmBeforeGame; }
    void setConfirmBeforeGame(bool value);
    bool freezeWhenHidden() const { return m_freezeWhenHidden; }
    void setFreezeWhenHidden(bool value);
    bool mediaControls() const { return m_mediaControls; }
    void setMediaControls(bool value);
    int defaultCloseAfter() const { return m_defaultCloseAfter; }
    void setDefaultCloseAfter(int seconds);
    bool closeAfterConfigurable() const { return m_closeAfterConfigurable; }
    void setCloseAfterConfigurable(bool configurable);
    QString closeAfterLabel() const { return m_closeAfterLabel; }
    void setCloseAfterLabel(const QString &label);

    QString unit() const { return m_unit; }
    void setUnit(const QString &unit);
    QString windowClass() const { return m_windowClass; }
    void setWindowClass(const QString &windowClass);
    quint32 appId() const { return m_appId; }
    void setAppId(quint32 appId);
    QString mprisName() const { return m_mprisName; }
    void setMprisName(const QString &name);
    QString mediaKindName() const { return m_mediaKindName; }
    void setMediaKindName(const QString &name);
    bool audioOnly() const { return m_audioOnly; }
    void setAudioOnly(bool audioOnly);
    bool allWindows() const { return m_allWindows; }
    void setAllWindows(bool all);
    bool alwaysResume() const { return m_alwaysResume; }
    void setAlwaysResume(bool alwaysResume);

    bool shown() const { return m_shown; }
    void setShown(bool shown);
    bool active() const { return m_active; }
    void setActive(bool active);
    int closeAfter() const { return m_closeAfter; }
    void setCloseAfter(int seconds);

    bool running() const { return m_running; }
    bool frozen() const { return m_frozen; }
    bool ready() const { return m_window != 0; }
    bool playing() const { return m_playing; }
    bool paused() const { return m_status == u"Paused"; }
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    bool background() const { return m_audioOnly || m_background; }
    bool coverOnly() const { return m_audioOnly || m_coverOnly; }
    bool pausedWhileAway() const { return m_pausedByUs; }

    // Start the service unless it runs already. `ready` follows when its window appears.
    Q_INVOKABLE void start();
    // Stop the service.
    Q_INVOKABLE void quit();
    Q_INVOKABLE void kill();
    // Pause what it plays; nothing happens if it plays nothing. It stays paused until someone
    // plays it again.
    Q_INVOKABLE void pause();
    // Pause it because it is left: resume() continues it when it is opened again.
    Q_INVOKABLE void pauseWhileAway();
    // Continue what pauseWhileAway() paused. Nothing else: what was paused another way (by
    // the user, for something else that plays, for sleep) stays paused.
    Q_INVOKABLE void resume();
    Q_INVOKABLE void togglePlay();

signals:
    void manifestChanged();
    void iconChanged();
    void unitChanged();
    void windowClassChanged();
    void appIdChanged();
    void mprisNameChanged();
    void mediaKindNameChanged();
    void allWindowsChanged();
    void alwaysResumeChanged();
    void shownChanged();
    void activeChanged();
    void closeAfterChanged();
    void runningChanged();
    void frozenChanged();
    void readyChanged();
    void playingChanged();
    void pausedChanged();
    void metadataChanged();
    void mediaKindChanged();
    void pausedWhileAwayChanged();
    // The program ended on its own (quit from its menu, or crashed) while it was running.
    void exited();

private slots:
    // systemd: something about the unit changed; read its state again.
    void unitPropertiesChanged();
    // The bus: a name appeared or went away (the program's MPRIS service, its media kind).
    void nameOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    // MPRIS: the player's properties changed.
    void playerPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);
    // The web app's media kind changed.
    void mediaKindPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    // systemd (session bus, org.freedesktop.systemd1): load the unit, follow its ActiveState.
    void watchUnit();
    void readUnitState();
    void setRunning(bool running);
    void updateCloseTimer();
    void updateFreeze();
    void freeze();
    void thaw();
    void stopUnit();
    // X11: look for the program's main window and tag it; a known window is checked for still
    // being there. Polled while the service runs.
    void checkWindow();
    QList<xcb_window_t> classWindows() const;
    xcb_window_t findWindow() const;
    void tag(xcb_window_t window);
    void setWindow(xcb_window_t window);
    // MPRIS (session bus): find the name with our prefix whose owner runs in our unit,
    // follow PlaybackStatus and Metadata.
    void findPlayer();
    void checkPlayer(const QString &busName);
    void setPlayer(const QString &busName);
    void setPlaying(bool playing);
    // MPRIS PlaybackStatus: "Playing", "Paused" or "Stopped".
    void setStatus(const QString &status);
    void play();
    void setMetadata(const QVariant &metadata);
    void setPausedByUs(bool paused);
    // The web app's media kind (session bus): follow Background and CoverOnly.
    void watchMediaKind();
    void readMediaKind(const QVariantMap &properties);
    void setMediaKind(bool background, bool coverOnly);

    QString m_id;
    QString m_name;
    QUrl m_icon;
    SwitchGame *m_switchGame = nullptr;
    bool m_coverIcon = false;
    bool m_returnToOrigin = false;
    bool m_voiceSearch = false;
    bool m_nowPlayingBar = false;
    bool m_watchesPlayback = false;
    bool m_confirmBeforeGame = false;
    bool m_freezeWhenHidden = false;
    bool m_mediaControls = false;
    int m_defaultCloseAfter = -1;
    bool m_closeAfterConfigurable = false;
    QString m_closeAfterLabel;

    QString m_unit;
    QString m_windowClass;
    QString m_mprisName;
    QString m_mediaKindName;
    quint32 m_appId = 0;

    bool m_shown = false;
    bool m_active = false;
    int m_closeAfter = -1;
    QTimer m_closeTimer;

    bool m_running = false;
    bool m_frozen = false;
    bool m_playing = false;
    // pauseWhileAway() paused it, and it hasn't played since: resume() may continue it.
    bool m_pausedByUs = false;
    QString m_status;
    // resume() came while the player wasn't back to "Paused" yet: Play once it is, if that
    // is soon.
    QTimer m_resumePending;
    bool m_alwaysResume = false;
    bool m_audioOnly = false;
    QString m_title;
    QString m_artist;
    bool m_background = false;
    bool m_coverOnly = false;
    // quit() was called: the service stopping is not "exited on its own".
    bool m_stopping = false;
    bool m_allWindows = false;
    // The windows tagged so far, when all of them are.
    QSet<xcb_window_t> m_tagged;
    QDBusObjectPath m_unitPath;
    xcb_connection_t *m_connection = nullptr;
    xcb_window_t m_root = 0;
    xcb_atom_t m_steamGameAtom = XCB_ATOM_NONE;
    xcb_window_t m_window = 0;
    // The full bus name of the program's MPRIS service, once seen.
    QString m_player;
    QTimer m_windowPoll;
};
