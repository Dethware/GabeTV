#include "Wav.h"

#include <QFile>
#include <QtEndian>

namespace {

constexpr quint16 FormatPcm = 1;

template<typename T>
void append(QByteArray &out, T value)
{
    value = qToLittleEndian(value);
    out.append(reinterpret_cast<const char *>(&value), sizeof(value));
}

} // namespace

bool writeWav(const QString &path, const QByteArray &pcm, int sampleRate, int channels)
{
    const int frameBytes = channels * int(sizeof(qint16));
    QByteArray header("RIFF");
    append(header, quint32(36 + pcm.size()));
    header.append("WAVEfmt ");
    append(header, quint32(16));
    append(header, FormatPcm);
    append(header, quint16(channels));
    append(header, quint32(sampleRate));
    append(header, quint32(sampleRate * frameBytes));
    append(header, quint16(frameBytes));
    append(header, quint16(16));
    header.append("data");
    append(header, quint32(pcm.size()));

    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(header) == header.size() && file.write(pcm) == pcm.size();
}

QByteArray readWav(const QString &path, int sampleRate, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return {};
    }
    const QByteArray all = file.readAll();
    if (!all.startsWith("RIFF") || all.mid(8, 4) != "WAVE") {
        *error = QStringLiteral("not a WAV file");
        return {};
    }
    bool rightFormat = false;
    for (qsizetype at = 12; at + 8 <= all.size();) {
        const QByteArray name = all.mid(at, 4);
        const auto size = qsizetype(qFromLittleEndian<quint32>(all.constData() + at + 4));
        const QByteArray chunk = all.mid(at + 8, size);
        if (name == "fmt " && chunk.size() >= 16) {
            rightFormat = qFromLittleEndian<quint16>(chunk.constData()) == FormatPcm
                && qFromLittleEndian<quint16>(chunk.constData() + 2) == 1
                && qFromLittleEndian<quint32>(chunk.constData() + 4) == quint32(sampleRate)
                && qFromLittleEndian<quint16>(chunk.constData() + 14) == 16;
        } else if (name == "data") {
            if (!rightFormat)
                break;
            return chunk;
        }
        at += 8 + size + size % 2;
    }
    *error = QStringLiteral("not 16-bit mono at %1 Hz").arg(sampleRate);
    return {};
}
