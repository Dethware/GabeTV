#include "SoundDip.h"

#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <optional>

Q_LOGGING_CATEGORY(lcDip, "assistant.dip")

namespace {

const QString Output = QStringLiteral("@DEFAULT_AUDIO_SINK@");

// Of the volume before. The scale is cubic: 0.4 is 24 dB down.
constexpr double DipFactor = 0.4;

constexpr int TimeoutMs = 1000;

QString statePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::StateLocation) + QStringLiteral("/volume-before-dip");
}

// wpctl takes about 10 ms; waiting for it keeps lower and restore in order.
std::optional<QString> wpctl(const QStringList &arguments)
{
    QProcess process;
    process.start(QStringLiteral("wpctl"), arguments);
    if (!process.waitForFinished(TimeoutMs) || process.exitCode() != 0) {
        qCWarning(lcDip) << "wpctl" << arguments << "failed:" << process.readAllStandardError().trimmed();
        return std::nullopt;
    }
    return QString::fromUtf8(process.readAllStandardOutput());
}

} // namespace

void SoundDip::lower()
{
    // Down already: the volume to go back to is the one in the file.
    if (QFile::exists(statePath()))
        return;
    // "Volume: 1.00", or "Volume: 1.00 [MUTED]".
    static const QRegularExpression number(QStringLiteral("Volume: ([0-9.]+)"));
    const QString volume =
        number.match(wpctl({QStringLiteral("get-volume"), Output}).value_or(QString())).captured(1);
    if (volume.isEmpty() || volume.toDouble() <= 0)
        return;

    QDir().mkpath(QFileInfo(statePath()).path());
    QSaveFile file(statePath());
    if (!file.open(QIODevice::WriteOnly) || file.write(volume.toUtf8()) < 0 || !file.commit()) {
        qCWarning(lcDip) << "can't write" << statePath() << "so the sound stays up:" << file.errorString();
        return;
    }
    wpctl({QStringLiteral("set-volume"), Output, QString::number(volume.toDouble() * DipFactor, 'f', 3)});
}

void SoundDip::restore()
{
    QFile file(statePath());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QString volume = QString::fromUtf8(file.readAll()).trimmed();
    file.close();
    bool valid = false;
    volume.toDouble(&valid);
    if (valid && !wpctl({QStringLiteral("set-volume"), Output, volume}))
        return; // The file stays, for the next try.
    file.remove();
}
