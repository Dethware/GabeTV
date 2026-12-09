#pragma once

#include "NavidromeConfig.h"

#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <functional>

Q_DECLARE_LOGGING_CATEGORY(lcNavidrome)

// Navidrome's Subsonic API (with OpenSubsonic's additions), as the TV's user
// (DEVELOPMENT.md, Navidrome). Every request signs in with Subsonic's token, md5(password +
// salt); one salt for the whole run, so a cover's URL is the same each time and Qt Quick's
// cache finds it.
//
// The Library and the Player make the requests; QML only asks for covers.
class NavidromeClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by main.cpp")

    // Whether navidrome.conf is there and complete.
    Q_PROPERTY(bool configured READ configured CONSTANT)

public:
    using Parameters = QList<std::pair<QString, QString>>;
    using Done = std::function<void(const QJsonObject &response)>;
    using Failed = std::function<void(const QString &error)>;

    explicit NavidromeClient(NavidromeConfig config, QObject *parent = nullptr);

    bool configured() const { return m_config.isComplete(); }

    // A request to `method` (`getAlbum`, …): `done` gets the answer's `subsonic-response`
    // when its status is ok, `failed` (if given) a message for people otherwise.
    void call(const QString &method, const Parameters &parameters, Done done, Failed failed = {});

    // URLs with the sign-in in them, for Image and for mpv. Never logged.
    Q_INVOKABLE QUrl coverUrl(const QString &coverArtId, int size) const;
    QUrl streamUrl(const QString &trackId) const;

private:
    QUrl signedUrl(const QString &method, const Parameters &parameters) const;

    NavidromeConfig m_config;
    QString m_salt;
    QString m_token;
    QNetworkAccessManager m_network;
};
