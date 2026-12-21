#include "Words.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

Q_LOGGING_CATEGORY(lcWords, "assistant.words")

namespace {

constexpr double DefaultStrength = 2;
constexpr double MaxStrength = 5;

const char Explanation[] = R"(# Words and names the voice assistant should expect, one per line. Used from the next press on.
#
#   Rammstein
#
# What it hears instead, or another name for it, goes after a "=", separated by commas:
#
#   Reggae = regarde, reggie
#   Weather = web, letter
#
# The TV's places, apps and games are known already. List one of them only to give it other
# names, as with Weather here; those count only when you ask to open it.

)";

QString configFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/assistant");
}

QString digits(const QString &word)
{
    static const QHash<QString, QString> numbers = [] {
        const QStringList words = {
            QStringLiteral("zero"),     QStringLiteral("one"),     QStringLiteral("two"),       QStringLiteral("three"),
            QStringLiteral("four"),     QStringLiteral("five"),    QStringLiteral("six"),       QStringLiteral("seven"),
            QStringLiteral("eight"),    QStringLiteral("nine"),    QStringLiteral("ten"),       QStringLiteral("eleven"),
            QStringLiteral("twelve"),   QStringLiteral("thirteen"), QStringLiteral("fourteen"), QStringLiteral("fifteen"),
            QStringLiteral("sixteen"),  QStringLiteral("seventeen"), QStringLiteral("eighteen"), QStringLiteral("nineteen"),
            QStringLiteral("twenty"),
        };
        QHash<QString, QString> result;
        for (qsizetype i = 0; i < words.size(); ++i)
            result.insert(words.at(i), QString::number(i));
        // As games are numbered; not the ones that are words or single letters too.
        result.insert(QStringLiteral("ii"), QStringLiteral("2"));
        result.insert(QStringLiteral("iii"), QStringLiteral("3"));
        result.insert(QStringLiteral("iv"), QStringLiteral("4"));
        result.insert(QStringLiteral("vi"), QStringLiteral("6"));
        return result;
    }();
    return numbers.value(word, word);
}

// As it would be said: no trademark signs, no punctuation but what is inside a word.
QString spoken(const QString &name)
{
    static const QRegularExpression notSpoken(QStringLiteral("[^\\p{L}\\p{M}\\p{N}'’\\-]+"));
    return QString(name).replace(notSpoken, QStringLiteral(" ")).replace(u'’', u'\'').simplified();
}

} // namespace

QString plainWords(const QString &text)
{
    QString letters;
    for (const QChar c : text.toLower().normalized(QString::NormalizationForm_D)) {
        if (c.isLetterOrNumber())
            letters += c;
        else if (c == u'&')
            letters += QStringLiteral(" and ");
        // Accents, and the apostrophe in "man's".
        else if (!c.isMark() && c != u'\'' && c != u'’')
            letters += u' ';
    }
    QStringList words = letters.split(u' ', Qt::SkipEmptyParts);
    std::transform(words.cbegin(), words.cend(), words.begin(), digits);
    return words.join(u' ');
}

QString Words::path()
{
    return configFolder() + QStringLiteral("/words.txt");
}

void Words::createFile()
{
    if (QFileInfo::exists(path()))
        return;
    QFile file(path());
    if (!QDir().mkpath(configFolder()) || !file.open(QIODevice::WriteOnly) || file.write(Explanation) < 0)
        qCWarning(lcWords) << "can't write" << path() << file.errorString();
}

void Words::reload()
{
    const QSettings settings(configFolder() + QStringLiteral("/assistant.conf"), QSettings::IniFormat);
    m_strength = std::clamp(settings.value(QStringLiteral("words/strength"), DefaultStrength).toDouble(), 0., MaxStrength);

    m_entries.clear();
    QFile file(path());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
    for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(u'#'))
            continue;
        Entry entry{trimmed.section(u'=', 0, 0).simplified(), {}};
        const QStringList others = trimmed.section(u'=', 1).split(u',');
        for (const QString &other : others) {
            if (const QString heard = other.simplified(); !heard.isEmpty())
                entry.heardAs << heard;
        }
        if (!entry.word.isEmpty())
            m_entries << entry;
    }
}

QList<Words::Entry> Words::namesHeardAs() const
{
    QList<Entry> result;
    for (const QString &name : m_names) {
        Entry entry{name, {}};
        for (const Entry &listed : m_entries) {
            if (plainWords(listed.word) == plainWords(name))
                entry.heardAs << listed.heardAs;
        }
        result << entry;
    }
    return result;
}

Words::Expected Words::expected() const
{
    QStringList words;
    const auto add = [&words](const QString &word) {
        const QString said = spoken(word);
        // It would hear single letters everywhere.
        if (said.size() < 2)
            return;
        // To the recognizer "Weather", "weather" and "WEATHER" are different words.
        QString capitalized = said.toLower();
        for (qsizetype i = 0; i < capitalized.size(); ++i) {
            if (i == 0 || capitalized.at(i - 1) == u' ')
                capitalized[i] = capitalized.at(i).toUpper();
        }
        words << said << capitalized << said.toLower();
    };
    for (const QString &name : m_names)
        add(name);
    for (const Entry &entry : m_entries)
        add(entry.word);
    words.removeDuplicates();
    return {words, m_strength};
}

QString Words::corrected(QString text) const
{
    QStringList names;
    for (const QString &name : m_names)
        names << plainWords(name);

    struct Correction
    {
        QString from;
        QString to;
    };
    QList<Correction> corrections;
    for (const Entry &entry : m_entries) {
        if (names.contains(plainWords(entry.word)))
            continue;
        for (const QString &heard : entry.heardAs)
            corrections << Correction{heard, entry.word};
    }
    // "ram stein" before "stein".
    std::stable_sort(corrections.begin(), corrections.end(),
                     [](const Correction &a, const Correction &b) { return a.from.size() > b.from.size(); });
    for (const Correction &correction : std::as_const(corrections)) {
        const QRegularExpression whole(QStringLiteral("(?<![\\p{L}\\p{N}])%1(?![\\p{L}\\p{N}])")
                                           .arg(QRegularExpression::escape(correction.from)),
                                       QRegularExpression::CaseInsensitiveOption
                                           | QRegularExpression::UseUnicodePropertiesOption);
        // Not replace(): in it a "\1" in the word would mean something.
        for (QRegularExpressionMatch match = whole.match(text); match.hasMatch();
             match = whole.match(text, match.capturedStart() + correction.to.size()))
            text.replace(match.capturedStart(), match.capturedLength(), correction.to);
    }
    return text;
}
