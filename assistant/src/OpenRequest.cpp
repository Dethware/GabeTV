#include "OpenRequest.h"

#include <QCoreApplication>
#include <QRegularExpression>

#include <algorithm>
#include <utility>
#include <vector>

namespace {

// Shorter ones are too easily something else.
constexpr qsizetype MinLetters = 4;
// The part of the letters that may differ.
constexpr double MaxDifference = 0.25;

struct Verb
{
    QString words;
    // Can only mean that something should be opened. After "play" may come anything.
    bool sure;
};

const QList<Verb> &verbs()
{
    // Longer ones before their beginnings.
    static const QList<Verb> list = {
        {QStringLiteral("open up"), true},   {QStringLiteral("open"), true},
        {QStringLiteral("launch"), true},    {QStringLiteral("switch to"), true},
        {QStringLiteral("go back to"), true}, {QStringLiteral("go to"), true},
        {QStringLiteral("go"), false},       {QStringLiteral("back to"), false},
        {QStringLiteral("take me to"), false}, {QStringLiteral("bring up"), false},
        {QStringLiteral("show me"), false},  {QStringLiteral("show"), false},
        {QStringLiteral("start"), false},    {QStringLiteral("run"), false},
        {QStringLiteral("play"), false},
    };
    return list;
}

bool dropStart(QString &text, const QString &words)
{
    if (!text.startsWith(words + u' '))
        return false;
    text.remove(0, words.size() + 1);
    return true;
}

bool dropEnd(QString &text, const QString &words)
{
    if (!text.endsWith(u' ' + words))
        return false;
    text.chop(words.size() + 1);
    return true;
}

// Any of them, as often as they come.
template <typename Drop>
void dropAll(QString &text, const QStringList &all, Drop drop)
{
    while (std::any_of(all.cbegin(), all.cend(), [&](const QString &words) { return drop(text, words); })) { }
}

QString withoutArticle(QString text)
{
    dropAll(text, {QStringLiteral("the"), QStringLiteral("my"), QStringLiteral("some"), QStringLiteral("a")}, dropStart);
    return text;
}

int editDistance(const QString &a, const QString &b)
{
    std::vector<int> row(size_t(b.size()) + 1);
    for (size_t i = 0; i < row.size(); ++i)
        row[i] = int(i);
    for (qsizetype i = 0; i < a.size(); ++i) {
        int diagonal = std::exchange(row[0], int(i) + 1);
        for (qsizetype j = 0; j < b.size(); ++j) {
            const size_t at = size_t(j) + 1;
            const int change = diagonal + (a.at(i) == b.at(j) ? 0 : 1);
            diagonal = row[at];
            row[at] = std::min({row[at] + 1, row[at - 1] + 1, change});
        }
    }
    return row.back();
}

QString letters(const QString &text)
{
    return QString(text).remove(u' ');
}

constexpr double NoMatch = 100;
constexpr double PartMatch = 1;
constexpr double SimilarMatch = 2;

// How far what was said is from a spelling of a name: 0 the same but for spaces, then a part
// of it, then something similar. Both are plainWords, without an article.
double distance(const QString &said, const QString &spelling)
{
    const QString saidLetters = letters(said);
    const QString nameLetters = letters(spelling);
    if (saidLetters == nameLetters)
        return 0;
    if (saidLetters.size() >= MinLetters && (u' ' + spelling + u' ').contains(u' ' + said + u' '))
        return PartMatch;

    const auto similar = [&saidLetters](const QString &other) {
        if (std::min(saidLetters.size(), other.size()) < MinLetters)
            return NoMatch;
        const double difference = editDistance(saidLetters, other) / double(std::max(saidLetters.size(), other.size()));
        return difference < MaxDifference ? SimilarMatch + difference : NoMatch;
    };
    // The whole name, or its beginning if only a few words were said.
    double result = similar(nameLetters);
    const qsizetype count = said.count(u' ') + 1;
    if (count > 1)
        result = std::min(result, similar(letters(spelling.section(u' ', 0, count - 1))));
    return result;
}

struct Matches
{
    double distance = NoMatch;
    QStringList names;
};

Matches match(const QString &said, const QList<Words::Entry> &names)
{
    Matches best;
    for (const Words::Entry &entry : names) {
        double nearest = distance(said, withoutArticle(plainWords(entry.word)));
        for (const QString &other : entry.heardAs)
            nearest = std::min(nearest, distance(said, withoutArticle(plainWords(other))));
        if (nearest < best.distance)
            best = {nearest, {entry.word}};
        else if (nearest == best.distance && nearest < NoMatch && !best.names.contains(entry.word))
            best.names << entry.word;
    }
    return best;
}

QString tr(const char *text)
{
    return QCoreApplication::translate("OpenRequest", text);
}

} // namespace

OpenRequest findOpenRequest(const QString &text, const QList<Words::Entry> &names)
{
    // More than one sentence is more than a request to open something.
    static const QRegularExpression sentenceEnd(QStringLiteral("[.?!]\\s+\\S"));
    if (names.isEmpty() || text.contains(sentenceEnd))
        return {};

    QString said = plainWords(text);
    dropAll(said,
            {QStringLiteral("please"), QStringLiteral("okay"), QStringLiteral("ok"), QStringLiteral("hey"),
             QStringLiteral("glados"), QStringLiteral("now"), QStringLiteral("can you"), QStringLiteral("could you")},
            dropStart);
    dropAll(said, {QStringLiteral("please"), QStringLiteral("now"), QStringLiteral("for me")}, dropEnd);

    const auto verb = std::find_if(verbs().cbegin(), verbs().cend(),
                                   [&said](const Verb &candidate) { return dropStart(said, candidate.words); });
    said = withoutArticle(said);
    if (said.isEmpty())
        return {};

    Matches found = match(said, names);
    if (verb == verbs().cend())
        return found.distance == 0 && found.names.size() == 1 ? OpenRequest{found.names.first(), {}} : OpenRequest{};
    // "Open the weather app".
    if (found.names.isEmpty()) {
        QString shorter = said;
        if (dropEnd(shorter, QStringLiteral("app")) || dropEnd(shorter, QStringLiteral("game")))
            found = match(shorter, names);
    }

    if (found.names.size() == 1)
        return {found.names.first(), {}};
    if (found.names.size() > 1)
        return {{}, tr("That could be %1.").arg(found.names.join(tr(" or ")))};
    return verb->sure ? OpenRequest{{}, tr("There is no %1 here.").arg(said)} : OpenRequest{};
}
