#pragma once

#include <QDateTime>
#include <QString>

// What one press of the Assistant button said, with what is known about it. All that the
// answering step gets: something new to know about what was said is a new field here.
struct Utterance
{
    enum class Kind { Unknown, Statement, Question };

    // With punctuation. Empty: nothing was understood.
    QString text;
    Kind kind = Kind::Unknown;
    // When the button was pressed.
    QDateTime when;
};

inline QString kindName(Utterance::Kind kind)
{
    switch (kind) {
    case Utterance::Kind::Statement:
        return QStringLiteral("statement");
    case Utterance::Kind::Question:
        return QStringLiteral("question");
    case Utterance::Kind::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}
