#include "AlbumPlaces.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace {

const QList<int> KeepForChoices = {0, 3600, 24 * 3600, 7 * 24 * 3600, 30 * 24 * 3600, -1};

QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/tvshell/tvshell.conf");
}

QString placesPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation)
           + QStringLiteral("/tvshell/album-places.json");
}

} // namespace

AlbumPlaces::AlbumPlaces(QObject *parent)
    : QObject(parent)
{
    QSettings s(settingsPath(), QSettings::IniFormat);
    const int keepFor = s.value(QStringLiteral("photos/rememberPlaceFor"), m_keepFor).toInt();
    if (KeepForChoices.contains(keepFor))
        m_keepFor = keepFor;

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2000);
    connect(&m_saveTimer, &QTimer::timeout, this, &AlbumPlaces::save);
    load();
}

AlbumPlaces::~AlbumPlaces()
{
    if (m_saveTimer.isActive())
        save();
}

void AlbumPlaces::setKeepFor(int seconds)
{
    if (m_keepFor == seconds || !KeepForChoices.contains(seconds))
        return;
    m_keepFor = seconds;
    QSettings s(settingsPath(), QSettings::IniFormat);
    s.setValue(QStringLiteral("photos/rememberPlaceFor"), m_keepFor);
    emit keepForChanged();
    // Shorter: what is now too old goes.
    save();
}

void AlbumPlaces::remember(const QString &key, const QString &assetId)
{
    if (m_keepFor == 0 || key.isEmpty() || assetId.isEmpty())
        return;
    m_places.insert(key, {assetId, QDateTime::currentDateTimeUtc()});
    m_saveTimer.start();
}

QString AlbumPlaces::place(const QString &key) const
{
    const auto it = m_places.constFind(key);
    return it == m_places.cend() || expired(*it) ? QString() : it->assetId;
}

bool AlbumPlaces::expired(const Place &place) const
{
    if (m_keepFor < 0)
        return false;
    return m_keepFor == 0 || place.visited.secsTo(QDateTime::currentDateTimeUtc()) > m_keepFor;
}

void AlbumPlaces::load()
{
    QFile file(placesPath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject places = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = places.begin(); it != places.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        const Place place{o.value(QStringLiteral("asset")).toString(),
                          QDateTime::fromString(o.value(QStringLiteral("visited")).toString(), Qt::ISODate)};
        if (!place.assetId.isEmpty() && place.visited.isValid() && !expired(place))
            m_places.insert(it.key(), place);
    }
}

void AlbumPlaces::save()
{
    m_saveTimer.stop();
    QJsonObject places;
    for (auto it = m_places.begin(); it != m_places.end();) {
        if (expired(*it)) {
            it = m_places.erase(it);
            continue;
        }
        places.insert(it.key(), QJsonObject{{QStringLiteral("asset"), it->assetId},
                                            {QStringLiteral("visited"), it->visited.toString(Qt::ISODate)}});
        ++it;
    }
    const QString path = placesPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(places).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
