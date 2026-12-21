#include "Recordings.h"

#include "Recognizer.h"
#include "Wav.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

Q_LOGGING_CATEGORY(lcRecordings, "assistant.recordings")

namespace {

constexpr int TvSampleRate = 48000;
constexpr int TvChannels = 2;
constexpr int TvFrameBytes = TvChannels * int(sizeof(qint16));
// The room hears the machine later than the monitor does (the TV, the soundbar): what plays
// as the button goes down was captured before it.
constexpr int TvLeadMs = 1000;
constexpr qsizetype TvLeadBytes = qsizetype(TvSampleRate) * TvLeadMs / 1000 * TvFrameBytes;

constexpr int CaptureRetryMs = 5000;

const QString EnabledKey = QStringLiteral("test/record");

QSettings settings()
{
    return QSettings(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                         + QStringLiteral("/assistant/assistant.conf"),
                     QSettings::IniFormat);
}

} // namespace

Recordings::Recordings(QObject *parent)
    : QObject(parent)
    , m_enabled(settings().value(EnabledKey, false).toBool())
{
    if (m_enabled) {
        qCInfo(lcRecordings) << "saving what is said in" << folder();
        startCapture();
    }
}

Recordings::~Recordings()
{
    stopCapture();
}

QString Recordings::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/assistant/recordings");
}

void Recordings::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    settings().setValue(EnabledKey, enabled);
    qCInfo(lcRecordings) << (enabled ? "saving what is said in" : "no longer saving to") << folder();
    if (enabled) {
        startCapture();
    } else {
        stopCapture();
        m_press = 0;
        m_clips.clear();
    }
}

void Recordings::startCapture()
{
    if (m_capture)
        return;
    m_capture = new QProcess(this);
    m_capture->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(m_capture, &QProcess::readyReadStandardOutput, this, &Recordings::captured);
    // It ends with PipeWire, which may be back in a moment.
    connect(m_capture, &QProcess::stateChanged, this, [this](QProcess::ProcessState state) {
        if (state != QProcess::NotRunning)
            return;
        qCWarning(lcRecordings) << "lost the machine's sound, trying again";
        m_capture->disconnect(this);
        m_capture->deleteLater();
        m_capture = nullptr;
        QTimer::singleShot(CaptureRetryMs, this, [this] {
            if (m_enabled)
                startCapture();
        });
    });
    m_capture->start(QStringLiteral("pw-cat"),
                     {QStringLiteral("--record"), QStringLiteral("--raw"), QStringLiteral("--format"),
                      QStringLiteral("s16"), QStringLiteral("--rate"), QString::number(TvSampleRate),
                      QStringLiteral("--channels"), QString::number(TvChannels), QStringLiteral("--latency"),
                      QStringLiteral("20ms"), QStringLiteral("--properties"),
                      QStringLiteral("node.name=assistant-monitor stream.capture.sink=true"), QStringLiteral("-")});
}

void Recordings::stopCapture()
{
    if (m_capture) {
        m_capture->disconnect(this);
        m_capture->kill();
        m_capture->waitForFinished(500);
        m_capture->deleteLater();
        m_capture = nullptr;
    }
    m_tv.clear();
}

void Recordings::captured()
{
    m_tv += m_capture->readAllStandardOutput();
    if (m_press == 0 && m_tv.size() > TvLeadBytes)
        m_tv.remove(0, (m_tv.size() - TvLeadBytes) / TvFrameBytes * TvFrameBytes);
}

void Recordings::begin(int press, const QDateTime &when)
{
    if (!m_enabled)
        return;
    m_press = press;
    m_sincePress.start();
    Clip clip;
    clip.when = when;
    m_clips.insert(press, clip);
}

void Recordings::microphoneStarted()
{
    if (m_press != 0)
        m_clips[m_press].microphoneDelayMs = m_sincePress.elapsed();
}

void Recordings::end(const QByteArray &microphone)
{
    if (m_press == 0)
        return;
    Clip &clip = m_clips[m_press];
    clip.microphone = microphone;
    clip.tv = m_tv;
    m_press = 0;
}

void Recordings::save(int press, const Utterance &utterance)
{
    const auto found = m_clips.constFind(press);
    if (found == m_clips.cend())
        return;
    const Clip clip = *found;
    m_clips.erase(found);

    // What people say at home: for the user's eyes only.
    QDir().mkpath(folder());
    QFile::setPermissions(folder(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const QString base =
        folder() + u'/' + clip.when.toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss-zzz"));
    const QJsonObject about{
        {QStringLiteral("when"), clip.when.toString(Qt::ISODateWithMs)},
        {QStringLiteral("text"), utterance.text},
        {QStringLiteral("kind"), kindName(utterance.kind)},
        {QStringLiteral("tvLeadMs"), TvLeadMs},
        {QStringLiteral("microphoneDelayMs"), clip.microphoneDelayMs},
    };
    QFile json(base + QStringLiteral(".json"));
    const bool saved = writeWav(base + QStringLiteral(".mic.wav"), clip.microphone, Recognizer::SampleRate, 1)
        && writeWav(base + QStringLiteral(".tv.wav"), clip.tv, TvSampleRate, TvChannels)
        && json.open(QIODevice::WriteOnly) && json.write(QJsonDocument(about).toJson()) > 0;
    if (saved)
        qCInfo(lcRecordings) << "saved" << base;
    else
        qCWarning(lcRecordings) << "couldn't save" << base;
}

void Recordings::discard(int press)
{
    m_clips.remove(press);
}
