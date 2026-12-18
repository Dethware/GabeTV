#pragma once

#include <QList>
#include <QNetworkAccessManager>
#include <QQmlNetworkAccessManagerFactory>

#include <atomic>
#include <functional>

// The network layer for everything the shell loads, QML images included. Request rules let
// the parts of the shell adjust requests for their own servers (photos adds the Immich API
// key) without this layer knowing them.
//
// Only the QML image-loading thread attaches the on-disk cache (~/.cache/tvshell/network):
// QNetworkDiskCache is not safe to share across two instances in the same directory.
class NetworkAccessManager : public QNetworkAccessManager
{
public:
    // Adjusts a request in place, or leaves it alone. It runs on whichever thread the
    // manager lives on (the QML engine has one per image-loading thread), so it must only
    // read what it captured.
    using RequestRule = std::function<void(QNetworkRequest &request)>;

    // Rules are added at start, before the QML engine loads anything; they are not
    // guarded for being added later.
    static void addRequestRule(RequestRule rule);

    explicit NetworkAccessManager(QObject *parent = nullptr, bool diskCache = false);

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override;

private:
    static QList<RequestRule> &rules();
};

// Installed on the QML engine, which creates one manager per loader thread.
class NetworkAccessManagerFactory : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override;

private:
    std::atomic<bool> m_cacheAttached{false};
};
