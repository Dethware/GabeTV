#include "Lyrics.h"

#include <QJsonArray>

Lyrics::Lyrics(QObject *parent)
    : QObject(parent)
{
}

void Lyrics::setLyricsList(const QJsonObject &lyricsList)
{
    // OpenSubsonic's structured lyrics: one entry per version (language, synced or not).
    // The first synced one, otherwise the first.
    const QJsonArray versions = lyricsList.value(QStringLiteral("structuredLyrics")).toArray();
    QJsonObject chosen;
    for (const QJsonValue &version : versions) {
        if (version[QStringLiteral("synced")].toBool()) {
            chosen = version.toObject();
            break;
        }
        if (chosen.isEmpty())
            chosen = version.toObject();
    }

    // An `offset` in the answer is left alone: Navidrome hasn't been seen sending one, and
    // which way it moves the lines is to be checked when it does.
    m_synced = chosen.value(QStringLiteral("synced")).toBool();
    m_lines.clear();
    const QJsonArray lines = chosen.value(QStringLiteral("line")).toArray();
    for (const QJsonValue &line : lines) {
        m_lines.append(QVariantMap{
            {QStringLiteral("text"), line[QStringLiteral("value")].toString()},
            {QStringLiteral("start"), m_synced ? line[QStringLiteral("start")].toInteger() : -1},
        });
    }
    m_currentLine = -1;
    emit linesChanged();
    emit currentLineChanged();
    setPosition(m_position);
}

void Lyrics::clear()
{
    m_lines.clear();
    m_synced = false;
    m_currentLine = -1;
    emit linesChanged();
    emit currentLineChanged();
}

void Lyrics::setPosition(qint64 positionMs)
{
    m_position = positionMs;
    if (!m_synced)
        return;
    // The last line that has started; usually the same one or the next.
    int line = -1;
    for (int i = 0; i < m_lines.size(); ++i) {
        if (m_lines[i].toMap().value(QStringLiteral("start")).toLongLong() > positionMs)
            break;
        line = i;
    }
    if (line == m_currentLine)
        return;
    m_currentLine = line;
    emit currentLineChanged();
}
