#include "SoundDip.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QLoggingCategory>
#include <QProcess>
#include <QStringList>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(lcDip, "assistant.dip")

namespace {

// 24 dB down.
constexpr double DipFactor = 0.063;
constexpr double Tolerance = 0.001;

constexpr int TimeoutMs = 1000;

// The assistant (Player), and the tone that keeps the soundbar from falling silent
// (system/soundbar-keepalive).
const QStringList LeftAlone{QStringLiteral("assistant-voice"), QStringLiteral("soundbar-keepalive")};

struct Stream
{
    int id;
    QList<double> set; // channelVolumes
    QList<double> applied; // softVolumes
};

QByteArray run(const QString &program, const QStringList &arguments)
{
    QProcess process;
    process.start(program, arguments);
    if (!process.waitForFinished(TimeoutMs) || process.exitCode() != 0) {
        qCWarning(lcDip) << program << arguments << "failed:" << process.errorString()
                         << process.readAllStandardError().trimmed();
        return {};
    }
    return process.readAllStandardOutput();
}

QList<double> numbers(const QJsonValue &value)
{
    QList<double> result;
    for (const QJsonValue &number : value.toArray())
        result.append(number.toDouble());
    return result;
}

QList<double> scaled(QList<double> volumes, double factor)
{
    for (double &volume : volumes)
        volume *= factor;
    return volumes;
}

bool same(const QList<double> &a, const QList<double> &b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](double x, double y) { return std::abs(x - y) < Tolerance; });
}

QList<Stream> streams()
{
    QList<Stream> result;
    const QJsonArray objects = QJsonDocument::fromJson(run(QStringLiteral("pw-dump"), {})).array();
    for (const QJsonValue &object : objects) {
        const QJsonObject info = object[QStringLiteral("info")].toObject();
        const QJsonObject properties = info[QStringLiteral("props")].toObject();
        if (properties[QStringLiteral("media.class")] != QStringLiteral("Stream/Output/Audio")
            || LeftAlone.contains(properties[QStringLiteral("node.name")].toString()))
            continue;
        const QJsonArray parameters = info[QStringLiteral("params")][QStringLiteral("Props")].toArray();
        for (const QJsonValue &parameter : parameters) {
            const Stream stream{object[QStringLiteral("id")].toInt(),
                                numbers(parameter[QStringLiteral("channelVolumes")]),
                                numbers(parameter[QStringLiteral("softVolumes")])};
            if (!stream.set.isEmpty() && stream.set.size() == stream.applied.size()) {
                result.append(stream);
                break;
            }
        }
    }
    return result;
}

void apply(const Stream &stream, const QList<double> &volumes)
{
    QStringList values;
    for (const double volume : volumes)
        values.append(QString::number(volume, 'f', 6));
    run(QStringLiteral("pw-cli"), {QStringLiteral("set-param"), QString::number(stream.id), QStringLiteral("Props"),
                                   QStringLiteral("{ softVolumes = [ %1 ] }").arg(values.join(u' '))});
}

} // namespace

void SoundDip::lower()
{
    for (const Stream &stream : streams()) {
        if (same(stream.applied, stream.set))
            apply(stream, scaled(stream.set, DipFactor));
    }
}

void SoundDip::restore()
{
    for (const Stream &stream : streams()) {
        if (same(stream.applied, scaled(stream.set, DipFactor)))
            apply(stream, stream.set);
    }
}
