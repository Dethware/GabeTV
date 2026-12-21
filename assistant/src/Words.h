#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The words and names that are likely to be said: what the shell can open, and what the user
// lists in ~/.config/assistant/words.txt. The recognizer leans towards them, and what it is
// known to hear instead is put right.
class Words
{
public:
    struct Entry
    {
        QString word;
        // What the recognizer makes of it when it gets it wrong, or other names for it.
        QStringList heardAs;
    };

    // What the recognizer gets.
    struct Expected
    {
        QStringList words;
        // How much it leans towards them: 0 not at all, 2 usual, above 3 it starts to hear
        // them where they weren't said.
        double strength = 0;
    };

    static QString path();
    // An empty list with an explanation, unless there is a file.
    static void createFile();

    // Reads the file and the strength again; cheap enough for every press.
    void reload();
    QList<Entry> entries() const { return m_entries; }

    // What can be opened, as the shell calls it.
    void setNames(const QStringList &names) { m_names = names; }
    QStringList names() const { return m_names; }
    // The same with what the user's list has on them.
    QList<Entry> namesHeardAs() const;

    Expected expected() const;
    // With the listed words where the recognizer wrote what they are heard as. Not for the
    // names above: "ring fit" is Ring Fit Adventure only for someone who wants it opened.
    QString corrected(QString text) const;

private:
    QList<Entry> m_entries;
    QStringList m_names;
    double m_strength = 0;
};

// A text's words for comparing: small letters, no punctuation or accents, numbers as digits.
QString plainWords(const QString &text);
