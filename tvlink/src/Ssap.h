#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QWebSocket>

#include <functional>

// The TV's local control interface ("second screen", SSAP): one WebSocket to
// wss://192.168.77.2:3001, JSON messages with an id, answered by the same id.
//
// On connecting it registers with the client key the TV gave when it was paired
// (~/.config/tvlink/client-key, never logged). Without a key it registers with nothing
// until pair() is called: pairing puts a prompt on the TV, and is only ever started by a
// person.
//
// It stays connected: when the TV goes to standby, comes back or the cable drops, it
// reconnects (every two seconds at first, every half minute after a while) and sets its
// subscriptions up again. A pulled cable doesn't end a TCP connection, so it pings every
// ten seconds and drops a connection that hasn't answered for 25.
//
// The pairing is unsigned, so the TV gives the basic permissions only: it answers reads,
// but refuses writes to its settings (401). Those go through luna(), an alert the TV
// closes at once (see there).
class Ssap : public QObject
{
    Q_OBJECT

public:
    // payload is the answer's payload; error is empty, or what the TV or this side said.
    using Reply = std::function<void(const QJsonObject &payload, const QString &error)>;

    explicit Ssap(QObject *parent = nullptr);

    // The TV's address on the cable (tv-link.network); TVLINK_ADDRESS overrides it.
    static QString address();

    // Registered with the TV: requests can go out.
    bool isConnected() const { return m_registered; }

    // Registers without a key: the TV shows its prompt; the key it gives is kept.
    void pair(Reply done);

    // One request, e.g. "ssap://audio/setVolume" with {"volume": 20}.
    void request(const QString &uri, const QJsonObject &payload, Reply reply);

    // The TV sends the current value at once and again whenever it changes. Kept across
    // reconnects; update is called with each.
    void subscribe(const QString &uri, const QJsonObject &payload, Reply update);

    // A call with the TV's own rights, for what the pairing may not do: an alert whose
    // onclose is the luna:// call, closed again by its id. With nothing but onclose, a
    // blank message and one empty button the alert never shows (onClick or onfail made it
    // flash). One setting key per call; a combined call left the TV on the wrong value. Its
    // answer doesn't come back: read the setting again to know.
    void luna(const QString &uri, const QJsonObject &params, Reply done);

signals:
    void connectedChanged(bool connected);

private:
    void open();
    void scheduleRetry();
    void registerClient();
    void send(const QJsonObject &message);
    void onMessage(const QString &text);
    void onClosed();
    void failPending(const QString &error);

    QWebSocket m_socket;
    QTimer m_retry;
    int m_failures = 0;
    QTimer m_ping;
    QElapsedTimer m_sincePong;
    bool m_registered = false;
    // Set while a pairing waits for the person at the TV.
    Reply m_pairing;
    int m_nextId = 1;
    QHash<QString, Reply> m_pending;
    struct Subscription
    {
        QString uri;
        QJsonObject payload;
        Reply update;
    };
    QHash<QString, Subscription> m_subscriptions;
};
