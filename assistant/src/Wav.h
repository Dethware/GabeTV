#pragma once

#include <QList>
#include <QString>

// 16-bit PCM in a WAV file.
bool writeWav(const QString &path, const QByteArray &pcm, int sampleRate, int channels);

// Empty, with a reason in `error`, unless it is 16-bit mono at `sampleRate`.
QByteArray readWav(const QString &path, int sampleRate, QString *error);
