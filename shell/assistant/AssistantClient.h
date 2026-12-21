#pragma once

#include "RemoteAssistant.h"

#include <QDBusConnection>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The shell's side of the voice assistant's service (../assistant, local.assistant on the
// session bus): hands it what the remote's microphone hears, and shows what comes back.
class AssistantClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The remote whose button and microphone are used.
    Q_PROPERTY(RemoteAssistant *remote READ remote WRITE setRemote NOTIFY remoteChanged REQUIRED)
    // What was understood from the last press, or why nothing was; empty when there is
    // nothing (more) to show.
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    // The service turns the output's volume down for a press and back up after it: a volume
    // change now is that, not the user's.
    Q_PROPERTY(bool changesVolume READ changesVolume NOTIFY changesVolumeChanged)

public:
    explicit AssistantClient(QObject *parent = nullptr);

    RemoteAssistant *remote() const { return m_remote; }
    void setRemote(RemoteAssistant *remote);
    QString message() const { return m_message; }
    bool changesVolume() const { return m_changesVolume; }

signals:
    void remoteChanged();
    void messageChanged();
    void changesVolumeChanged();

private slots:
    void onStateChanged(const QString &state);
    void onHeard(const QString &text, const QString &kind);
    void onFailed(const QString &reason);

private:
    void press();
    void release();
    void call(const QString &method, const QVariantList &arguments = {});
    void setMessage(const QString &message);
    void setChangesVolume(bool changes);

    QPointer<RemoteAssistant> m_remote;
    QString m_message;
    bool m_changesVolume = false;
    // Takes the message away.
    QTimer m_hide;
    // The volume's way back up, after a release.
    QTimer m_settle;
};
