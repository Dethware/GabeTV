#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// The current track's lyrics, from Navidrome (OpenSubsonic's structured lyrics): synced ones
// where there are any, otherwise plain lines. `lines` is a list of { text, start } (start in
// milliseconds, -1 when not synced); `currentLine` is the one sung at the player's position.
class Lyrics : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The Player's")

    Q_PROPERTY(QVariantList lines READ lines NOTIFY linesChanged)
    Q_PROPERTY(bool synced READ synced NOTIFY linesChanged)
    Q_PROPERTY(int currentLine READ currentLine NOTIFY currentLineChanged)

public:
    explicit Lyrics(QObject *parent = nullptr);

    QVariantList lines() const { return m_lines; }
    bool synced() const { return m_synced; }
    int currentLine() const { return m_currentLine; }

    // From getLyricsBySongId's `lyricsList`; empty for none.
    void setLyricsList(const QJsonObject &lyricsList);
    void clear();
    void setPosition(qint64 positionMs);

signals:
    void linesChanged();
    void currentLineChanged();

private:
    QVariantList m_lines;
    // When each line starts, for finding the sung one.
    QList<qint64> m_starts;
    bool m_synced = false;
    int m_currentLine = -1;
    qint64 m_position = 0;
};
