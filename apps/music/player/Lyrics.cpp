#include "Lyrics.h"

#include <QJsonArray>

#include <algorithm>

namespace {

// A line counts as sung this much before its time. A seek to a line's start can land a few
// milliseconds short of it, which made the line before flash up as the sung one; and a line
// shown a moment early reads better than one shown late.
constexpr qint64 LeadMs = 200;

} // namespace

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
    m_starts.clear();
    const QJsonArray lines = chosen.value(QStringLiteral("line")).toArray();
    for (const QJsonValue &line : lines) {
        const qint64 start = m_synced ? line[QStringLiteral("start")].toInteger() : -1;
        m_starts.append(start);
        m_lines.append(QVariantMap{{QStringLiteral("text"), line[QStringLiteral("value")].toString()},
                                   {QStringLiteral("start"), start}});
    }
    m_currentLine = -1;
    emit linesChanged();
    emit currentLineChanged();
    setPosition(m_position);
}

void Lyrics::clear()
{
    m_lines.clear();
    m_starts.clear();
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
    // The last line that has started (or is about to).
    const int line =
        int(std::upper_bound(m_starts.begin(), m_starts.end(), positionMs + LeadMs) - m_starts.begin()) - 1;
    if (line == m_currentLine)
        return;
    m_currentLine = line;
    emit currentLineChanged();
}
