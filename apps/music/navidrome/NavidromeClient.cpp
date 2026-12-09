#include "NavidromeClient.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QUrlQuery>

Q_LOGGING_CATEGORY(lcNavidrome, "music.navidrome")

namespace {

// Subsonic's API version we speak, and the client name Navidrome shows.
constexpr auto ApiVersion = "1.16.1";
constexpr auto ClientName = "gabetv-music";

} // namespace

NavidromeClient::NavidromeClient(NavidromeConfig config, QObject *parent)
    : QObject(parent)
    , m_config(std::move(config))
    , m_salt(QString::number(QRandomGenerator::global()->generate64(), 36))
{
    m_token = QString::fromLatin1(
        QCryptographicHash::hash((m_config.password + m_salt).toUtf8(), QCryptographicHash::Md5).toHex());
    m_network.setTransferTimeout(15000);
}

void NavidromeClient::call(const QString &method, const Parameters &parameters, Done done, Failed failed)
{
    if (!configured()) {
        if (failed)
            failed(tr("The TV isn't signed in to Navidrome."));
        return;
    }
    QNetworkReply *reply = m_network.get(QNetworkRequest(signedUrl(method, parameters)));
    connect(reply, &QNetworkReply::finished, this, [reply, method, done = std::move(done), failed = std::move(failed)] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            // The error string names the URL, which carries the sign-in: only the kind of error.
            qCWarning(lcNavidrome) << method << "failed:" << reply->error();
            if (failed)
                failed(tr("Navidrome isn't answering."));
            return;
        }
        const QJsonObject response =
            QJsonDocument::fromJson(reply->readAll()).object().value(QStringLiteral("subsonic-response")).toObject();
        if (response.value(QStringLiteral("status")).toString() != QStringLiteral("ok")) {
            const QJsonObject error = response.value(QStringLiteral("error")).toObject();
            const QString message = error.value(QStringLiteral("message")).toString();
            qCWarning(lcNavidrome) << method << "refused:" << error.value(QStringLiteral("code")).toInt() << message;
            if (failed)
                failed(message.isEmpty() ? tr("Navidrome refused.") : message);
            return;
        }
        done(response);
    });
}

QUrl NavidromeClient::coverUrl(const QString &coverArtId, int size) const
{
    if (coverArtId.isEmpty() || !configured())
        return {};
    return signedUrl(QStringLiteral("getCoverArt"),
                     {{QStringLiteral("id"), coverArtId}, {QStringLiteral("size"), QString::number(size)}});
}

QUrl NavidromeClient::streamUrl(const QString &trackId) const
{
    // The file as it is: mpv decodes everything in the library.
    return signedUrl(QStringLiteral("stream"), {{QStringLiteral("id"), trackId}, {QStringLiteral("format"), QStringLiteral("raw")}});
}

QUrl NavidromeClient::signedUrl(const QString &method, const Parameters &parameters) const
{
    QUrl url = m_config.url;
    url.setPath(url.path().chopped(url.path().endsWith(u'/') ? 1 : 0) + QStringLiteral("/rest/") + method);

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("u"), QString::fromUtf8(QUrl::toPercentEncoding(m_config.user)));
    query.addQueryItem(QStringLiteral("t"), m_token);
    query.addQueryItem(QStringLiteral("s"), m_salt);
    query.addQueryItem(QStringLiteral("v"), QString::fromLatin1(ApiVersion));
    query.addQueryItem(QStringLiteral("c"), QString::fromLatin1(ClientName));
    query.addQueryItem(QStringLiteral("f"), QStringLiteral("json"));
    for (const auto &[name, value] : parameters)
        query.addQueryItem(name, QString::fromUtf8(QUrl::toPercentEncoding(value)));
    url.setQuery(query);
    return url;
}
