#include "Words.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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
)";

QString configFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/assistant");
}

// As it would be said: no trademark signs, no punctuation but what is inside a word.
QString spoken(const QString &name)
{
    static const QRegularExpression notSpoken(QStringLiteral("[^\\p{L}\\p{M}\\p{N}'’\\-]+"));
    return QString(name).replace(notSpoken, QStringLiteral(" ")).replace(u'’', u'\'').simplified();
}

} // namespace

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
    for (const Entry &entry : m_entries)
        add(entry.word);
    words.removeDuplicates();
    return {words, m_strength};
}

QString Words::corrected(QString text) const
{
    struct Correction
    {
        QString from;
        QString to;
    };
    QList<Correction> corrections;
    for (const Entry &entry : m_entries) {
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
