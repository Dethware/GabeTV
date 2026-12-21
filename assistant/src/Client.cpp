#include "Client.h"

#include "Recognizer.h"
#include "Recordings.h"
#include "Wav.h"
#include "Words.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QTextStream>
#include <QThread>

namespace {

const char Help[] = R"(Commands for the voice assistant's service:

  assistant say "some text"        say it
  assistant transcribe FILE...     what it understands from recordings (.mic.wav)
  assistant words                  the words it expects, and the file to add yours to
  assistant press FILE             the same as saying the recording into the remote
  assistant record on|off|status   save what is said into the remote, for testing
)";

constexpr int PacketMs = 20;
// Longer than it takes the service to notice that nobody speaks any more.
constexpr int TrailMs = 1500;
constexpr int CallTimeoutMs = 120000;

int fail(const QString &message)
{
    QTextStream(stderr) << message << Qt::endl;
    return 1;
}

int transcribe(QDBusInterface &service, const QStringList &files)
{
    QTextStream out(stdout);
    int result = 0;
    for (const QString &file : files) {
        QString error;
        const QByteArray pcm = readWav(file, Recognizer::SampleRate, &error);
        if (!error.isEmpty()) {
            result = fail(file + QStringLiteral(": ") + error);
            continue;
        }
        const QDBusMessage reply = service.call(QStringLiteral("Transcribe"), pcm);
        if (reply.type() == QDBusMessage::ErrorMessage)
            return fail(reply.errorMessage());
        out << file << '\t' << reply.arguments().value(1).toString() << '\t' << reply.arguments().value(0).toString();
        if (const QString opens = reply.arguments().value(2).toString(); !opens.isEmpty())
            out << "\topens " << opens;
        out << Qt::endl;
    }
    return result;
}

int words(const QDBusInterface &service)
{
    Words words;
    words.reload();
    const QStringList names = service.property("Names").toStringList();
    words.setNames(names);
    QTextStream out(stdout);
    out << "How much it leans towards them: " << words.expected().strength << "\n\n";
    const auto list = [&out](const QList<Words::Entry> &entries) {
        for (const Words::Entry &entry : entries) {
            out << "  " << entry.word;
            if (!entry.heardAs.isEmpty())
                out << " = " << entry.heardAs.join(QStringLiteral(", "));
            out << '\n';
        }
    };
    out << "What the TV can open" << (names.isEmpty() ? " isn't known yet: press the Assistant button once\n" : ":\n");
    list(words.namesHeardAs());
    out << "\nYour words, from " << Words::path() << ":\n";
    list(words.entries());
    return 0;
}

// At the speed it was said, as the remote would send it.
int press(QDBusInterface &service, const QString &file)
{
    QString error;
    QByteArray pcm = readWav(file, Recognizer::SampleRate, &error);
    if (!error.isEmpty())
        return fail(file + QStringLiteral(": ") + error);
    const qsizetype packet = qsizetype(Recognizer::SampleRate) * PacketMs / 1000 * qsizetype(sizeof(qint16));
    pcm.append(TrailMs / PacketMs * packet, '\0');
    service.call(QStringLiteral("Start"));
    for (qsizetype at = 0; at < pcm.size(); at += packet) {
        service.call(QStringLiteral("Audio"), pcm.mid(at, packet));
        QThread::msleep(PacketMs);
    }
    const QDBusMessage reply = service.call(QStringLiteral("Stop"));
    return reply.type() == QDBusMessage::ErrorMessage ? fail(reply.errorMessage()) : 0;
}

} // namespace

int runClient(const QStringList &arguments)
{
    const QString command = arguments.value(0);
    const QStringList rest = arguments.mid(1);

    QDBusInterface service(QStringLiteral("local.assistant"), QStringLiteral("/local/assistant"),
                           QStringLiteral("local.assistant"), QDBusConnection::sessionBus());
    service.setTimeout(CallTimeoutMs);
    const auto running = [&service] { return service.isValid(); };
    const QString notRunning = QStringLiteral("the service isn't running (systemctl --user status assistant)");

    if (command == QLatin1String("say") && !rest.isEmpty()) {
        if (!running())
            return fail(notRunning);
        const QDBusMessage reply = service.call(QStringLiteral("Say"), rest.join(u' '));
        return reply.type() == QDBusMessage::ErrorMessage ? fail(reply.errorMessage()) : 0;
    }
    if (command == QLatin1String("transcribe") && !rest.isEmpty())
        return running() ? transcribe(service, rest) : fail(notRunning);
    if (command == QLatin1String("words") && rest.isEmpty())
        return running() ? words(service) : fail(notRunning);
    if (command == QLatin1String("press") && rest.size() == 1)
        return running() ? press(service, rest.first()) : fail(notRunning);
    if (command == QLatin1String("record") && rest.size() == 1) {
        if (!running())
            return fail(notRunning);
        const QString what = rest.first();
        if (what == QLatin1String("on") || what == QLatin1String("off")) {
            const QDBusMessage reply = service.call(QStringLiteral("SetRecording"), what == QLatin1String("on"));
            if (reply.type() == QDBusMessage::ErrorMessage)
                return fail(reply.errorMessage());
        } else if (what != QLatin1String("status")) {
            return fail(QString::fromLatin1(Help));
        }
        const bool on = service.property("Recording").toBool();
        QTextStream(stdout) << (on ? "on: saving in " : "off; saved ones are in ") << Recordings::folder() << Qt::endl;
        return 0;
    }
    QTextStream(command == QLatin1String("help") ? stdout : stderr) << Help;
    return command == QLatin1String("help") ? 0 : 1;
}
