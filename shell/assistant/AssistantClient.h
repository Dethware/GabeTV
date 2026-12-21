#pragma once

#include "RemoteAssistant.h"

#include <QDBusConnection>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// The shell's side of the voice assistant's service (../assistant, local.assistant on the
// session bus): hands it what the remote's microphone hears, closes the microphone when the
// service has heard enough, shows what comes back, and passes on what is to be opened. Or, over a web app that searches by
// voice, hands the words to it (../apps/webapp, VoiceSearch): the assistant doesn't answer then.
class AssistantClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The remote whose button and microphone are used.
    Q_PROPERTY(RemoteAssistant *remote READ remote WRITE setRemote NOTIFY remoteChanged REQUIRED)
    // The bus name of the web app on screen that searches for what is said, such as
    // "local.webapp.youtube"; empty: the assistant answers.
    Q_PROPERTY(QString searchService READ searchService WRITE setSearchService NOTIFY searchServiceChanged)
    // What openRequested can be asked for: names of places, apps and games as people say them.
    Q_PROPERTY(QStringList names READ names WRITE setNames NOTIFY namesChanged)
    // What was understood from the last press, or why nothing was; empty when there is
    // nothing (more) to show.
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)

public:
    explicit AssistantClient(QObject *parent = nullptr);

    RemoteAssistant *remote() const { return m_remote; }
    void setRemote(RemoteAssistant *remote);
    QString searchService() const { return m_searchService; }
    void setSearchService(const QString &service);
    QStringList names() const { return m_names; }
    void setNames(const QStringList &names);
    QString message() const { return m_message; }

signals:
    void remoteChanged();
    void searchServiceChanged();
    void namesChanged();
    void messageChanged();
    // Someone asked to open this, one of the names.
    void openRequested(const QString &name);

private slots:
    void onStateChanged(const QString &state);
    void onHeard(const QString &text, const QString &kind);
    void onOpen(const QString &name);
    void onFailed(const QString &reason);

private:
    void press();
    void release();
    // To the web app this press is for.
    void tellApp(const QString &method, const QVariant &argument);
    void call(const QString &method, const QVariantList &arguments = {});
    void setMessage(const QString &message);

    QPointer<RemoteAssistant> m_remote;
    QStringList m_names;
    QString m_searchService;
    // searchService when the button was pressed; empty again once the words are there.
    QString m_searchIn;
    // The service has started on this press. Until then its state is about an earlier one.
    bool m_started = false;
    QString m_message;
    // Takes the message away.
    QTimer m_hide;
};
