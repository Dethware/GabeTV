#include "PresetLibrary.h"

#include "ProjectMSupport.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QRandomGenerator>
#include <QSaveFile>

#include <algorithm>
#include <map>

Q_LOGGING_CATEGORY(lcLibrary, "visualizer.presets")

namespace {

// What the check measured against a preset (PresetCheck.h), or empty. Set against the
// viewer's first marks: big brightness jumps three times a second or more came with a third
// of the presets they turned off and one of those they liked; darkness and stillness told the
// two apart not at all (the log, "Checking every preset").
QString checkDoubt(const QJsonObject &check)
{
    if (check.contains(QLatin1String("failed")))
        return QStringLiteral("failed");
    if (!LoadLog::flaws(check.value(QLatin1String("problems")).toVariant().toStringList()).isEmpty())
        return QStringLiteral("problems");
    if (check.value(QLatin1String("jumps")).toDouble() >= 3)
        return QStringLiteral("flashing");
    return {};
}

QString folderOf(const QString &file)
{
    return QFileInfo(file).absolutePath();
}

void shuffle(QList<QString> &list)
{
    std::shuffle(list.begin(), list.end(), *QRandomGenerator::global());
}

QJsonArray sorted(const QSet<QString> &set)
{
    QList<QString> list(set.begin(), set.end());
    std::sort(list.begin(), list.end());
    QJsonArray array;
    for (const QString &item : list)
        array.append(item);
    return array;
}

} // namespace

PresetLibrary::PresetLibrary(QObject *parent)
    : QObject(parent)
{
}

void PresetLibrary::setPresetsFolder(const QString &folder)
{
    if (m_presetsFolder == folder)
        return;
    m_presetsFolder = folder;
    emit presetsFolderChanged();
}

void PresetLibrary::setMarksFile(const QString &file)
{
    if (m_marksFile == file)
        return;
    m_marksFile = file;
    emit marksFileChanged();
}

void PresetLibrary::setChecksFile(const QString &file)
{
    if (m_checksFile == file)
        return;
    m_checksFile = file;
    emit checksFileChanged();
}

void PresetLibrary::componentComplete()
{
    scan();
    loadMarks();
    loadChecks();
    qCInfo(lcLibrary, "%lld presets, %lld good, %lld off, %lld broken, %lld checked",
           qlonglong(m_presets.size()), qlonglong(m_good.size()), qlonglong(m_off.size()),
           qlonglong(m_broken.size()), qlonglong(m_checks.size()));
    // The good ones, once there are any.
    m_mode = m_good.isEmpty() ? Mode::All : Mode::Good;
    emit modeChanged();
    emit marksChanged();
    buildOrder();
    next();
}

QList<QString> PresetLibrary::find(const QString &folder)
{
    QList<QString> presets;
    const QDir root(folder);
    QDirIterator it(folder, {QStringLiteral("*.milk")}, QDir::Files,
                    QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
    while (it.hasNext()) {
        const QString preset = root.relativeFilePath(it.next());
        // Cream of the Crop's "! Transition" presets fade to black: for between presets, which
        // projectM does by itself.
        if (preset.contains(QLatin1String("/! Transition/")))
            continue;
        presets.append(preset);
    }
    std::sort(presets.begin(), presets.end());
    return presets;
}

void PresetLibrary::scan()
{
    m_presets = find(m_presetsFolder);
}

void PresetLibrary::loadMarks()
{
    QFile file(m_marksFile);
    if (!file.open(QIODevice::ReadOnly))
        return; // none yet
    QJsonParseError error;
    const QJsonObject marks = QJsonDocument::fromJson(file.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError) {
        qCWarning(lcLibrary, "%s: %s", qPrintable(m_marksFile), qPrintable(error.errorString()));
        return;
    }
    // Marks on presets that aren't there (any more) are kept: a pack may come back.
    for (const QJsonValue &preset : marks.value(QStringLiteral("good")).toArray())
        m_good.insert(preset.toString());
    for (const QJsonValue &preset : marks.value(QStringLiteral("off")).toArray())
        m_off.insert(preset.toString());
    const QJsonObject broken = marks.value(QStringLiteral("broken")).toObject();
    for (auto it = broken.begin(); it != broken.end(); ++it)
        m_broken.insert(it.key(), it.value().toString());
}

// One line of JSON per preset checked. Only what is still there counts.
void PresetLibrary::loadChecks()
{
    QFile file(m_checksFile);
    if (!file.open(QIODevice::ReadOnly))
        return; // not checked
    const QSet<QString> presets(m_presets.begin(), m_presets.end());
    while (!file.atEnd()) {
        const QJsonObject check = QJsonDocument::fromJson(file.readLine()).object();
        const QString preset = check.value(QLatin1String("preset")).toString();
        if (!presets.contains(preset))
            continue;
        m_checks.insert(preset, {checkDoubt(check), check.value(QLatin1String("jumps")).toDouble()});
    }
    std::map<QString, int> doubts;
    for (const Check &check : std::as_const(m_checks))
        if (!check.doubt.isEmpty())
            ++doubts[check.doubt];
    for (const auto &[doubt, count] : doubts)
        qCInfo(lcLibrary, "doubtful by the check, %s: %d", qPrintable(doubt), count);
}

void PresetLibrary::saveMarks() const
{
    if (m_marksFile.isEmpty())
        return;
    QDir().mkpath(folderOf(m_marksFile));
    QJsonObject broken;
    for (auto it = m_broken.begin(); it != m_broken.end(); ++it)
        broken.insert(it.key(), it.value());
    const QJsonObject marks{
        {QStringLiteral("good"), sorted(m_good)},
        {QStringLiteral("off"), sorted(m_off)},
        {QStringLiteral("broken"), broken},
    };
    QSaveFile file(m_marksFile);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcLibrary, "can't write %s: %s", qPrintable(m_marksFile), qPrintable(file.errorString()));
        return;
    }
    file.write(QJsonDocument(marks).toJson());
    if (!file.commit())
        qCWarning(lcLibrary, "can't write %s: %s", qPrintable(m_marksFile), qPrintable(file.errorString()));
}

void PresetLibrary::setMode(Mode mode)
{
    if (m_mode == mode)
        return;
    m_mode = mode;
    qCInfo(lcLibrary) << "showing" << mode;
    emit modeChanged();
    buildOrder();
    next();
}

// A new shuffled way through. In `all`, unmarked presets come before the good ones (it is for
// finding new ones), and those the check found nothing against before the doubtful ones. The
// one shown now doesn't come first again.
void PresetLibrary::buildOrder()
{
    m_order.clear();
    m_position = -1;
    if (m_mode == Mode::Good) {
        for (const QString &preset : m_presets)
            if (m_good.contains(preset))
                m_order.append(preset);
        shuffle(m_order);
    } else {
        QList<QString> doubtful, good;
        for (const QString &preset : m_presets) {
            if (m_good.contains(preset))
                good.append(preset);
            else if (!fits(preset))
                continue;
            else if (doubt(preset) > 0)
                doubtful.append(preset);
            else
                m_order.append(preset);
        }
        shuffle(m_order);
        shuffle(doubtful);
        shuffle(good);
        m_order.append(doubtful);
        m_order.append(good);
    }
    if (m_order.size() > 1 && m_order.first() == m_current)
        m_order.swapItemsAt(0, m_order.size() - 1);
}

bool PresetLibrary::fits(const QString &preset) const
{
    if (m_good.contains(preset))
        return true;
    if (m_mode == Mode::Good)
        return false;
    return !m_off.contains(preset) && !m_broken.contains(preset);
}

int PresetLibrary::everythingCount() const
{
    int count = 0;
    for (const QString &preset : m_presets)
        count += m_good.contains(preset) || (!m_off.contains(preset) && !m_broken.contains(preset));
    return count;
}

int PresetLibrary::doubt(const QString &preset) const
{
    const QString found = m_checks.value(preset).doubt;
    if (found.isEmpty())
        return 0;
    if (found == QLatin1String("flashing"))
        return 1;
    if (found == QLatin1String("problems"))
        return 2;
    return 3;
}

QStringList PresetLibrary::browseOrder() const
{
    QStringList order;
    for (const QString &preset : m_presets)
        if (m_good.contains(preset) || (!m_off.contains(preset) && !m_broken.contains(preset)))
            order.append(preset);
    // m_presets is sorted by path, so a folder's presets are together; within a folder, the
    // least doubtful first, and among the flashing ones the calmer first.
    const auto folder = [](const QString &preset) { return preset.left(preset.lastIndexOf(QLatin1Char('/'))); };
    std::stable_sort(order.begin(), order.end(), [&](const QString &a, const QString &b) {
        const QString folderA = folder(a), folderB = folder(b);
        if (folderA != folderB)
            return folderA < folderB;
        const int doubtA = doubt(a), doubtB = doubt(b);
        if (doubtA != doubtB)
            return doubtA < doubtB;
        if (doubtA == 1)
            return m_checks.value(a).jumps < m_checks.value(b).jumps;
        return false;
    });
    return order;
}

void PresetLibrary::showPreset(const QString &preset)
{
    if (preset != m_current)
        show(preset);
}

QString PresetLibrary::doubtOf(const QString &preset) const
{
    return m_checks.value(preset).doubt;
}

void PresetLibrary::next()
{
    // Marks change along the way: skip what doesn't fit any more. At the end, a new order.
    for (int round = 0; round < 2; ++round) {
        while (++m_position < m_order.size()) {
            if (fits(m_order.at(m_position)) && m_order.at(m_position) != m_current) {
                show(m_order.at(m_position));
                return;
            }
        }
        buildOrder();
    }
    // Nothing (else) to show. With no good ones left, everything.
    if (m_mode == Mode::Good && m_good.isEmpty())
        setMode(Mode::All);
}

void PresetLibrary::previous()
{
    for (int position = m_position - 1; position >= 0; --position) {
        if (fits(m_order.at(position))) {
            m_position = position;
            show(m_order.at(position));
            return;
        }
    }
}

void PresetLibrary::show(const QString &preset)
{
    m_current = preset;
    qCInfo(lcLibrary, "%s", qPrintable(preset));
    emit currentChanged();
    emit markChanged();
}

void PresetLibrary::marksEdited()
{
    saveMarks();
    ++m_revision;
    emit marksChanged();
    emit markChanged();
}

void PresetLibrary::toggleGood()
{
    toggleGoodOf(m_current);
}

void PresetLibrary::toggleGoodOf(const QString &preset)
{
    if (preset.isEmpty())
        return;
    if (m_good.remove(preset)) {
        qCInfo(lcLibrary, "not good any more: %s", qPrintable(preset));
    } else {
        m_good.insert(preset);
        m_off.remove(preset);
        qCInfo(lcLibrary, "good: %s", qPrintable(preset));
    }
    marksEdited();
}

void PresetLibrary::setOff(const QString &preset, bool off)
{
    if (preset.isEmpty() || m_off.contains(preset) == off)
        return;
    if (off) {
        m_off.insert(preset);
        m_good.remove(preset);
        m_lastOff = preset;
        qCInfo(lcLibrary, "off: %s", qPrintable(preset));
    } else {
        m_off.remove(preset);
        if (m_lastOff == preset)
            m_lastOff.clear();
        qCInfo(lcLibrary, "on again: %s", qPrintable(preset));
    }
    marksEdited();
    emit lastOffChanged();
}

void PresetLibrary::turnOff()
{
    if (m_current.isEmpty())
        return;
    setOff(m_current, true);
    next();
}

void PresetLibrary::undoOff()
{
    if (m_lastOff.isEmpty())
        return;
    const QString preset = m_lastOff;
    setOff(preset, false);
    // Shown again, here in the order, so Left comes back to what was before it.
    m_order.insert(m_position + 1, preset);
    ++m_position;
    show(preset);
}

void PresetLibrary::markBroken(const QString &path, const QString &message)
{
    const QString preset = QDir(m_presetsFolder).relativeFilePath(path);
    if (!m_presets.contains(preset))
        return;
    m_broken.insert(preset, message);
    m_good.remove(preset);
    qCWarning(lcLibrary, "broken: %s: %s", qPrintable(preset), qPrintable(message));
    marksEdited();
}

PresetLibrary::Mark PresetLibrary::markOf(const QString &preset) const
{
    if (m_broken.contains(preset))
        return Mark::Broken;
    if (m_off.contains(preset))
        return Mark::Off;
    if (m_good.contains(preset))
        return Mark::Good;
    return Mark::None;
}

QString PresetLibrary::pathOf(const QString &preset) const
{
    return preset.isEmpty() ? QString() : QDir(m_presetsFolder).filePath(preset);
}

QString PresetLibrary::nameOf(const QString &preset) const
{
    return QFileInfo(preset).completeBaseName();
}

QString PresetLibrary::groupOf(const QString &preset) const
{
    QStringList parts = preset.split(QLatin1Char('/'));
    if (parts.size() < 3)
        return {};
    return parts.mid(1, parts.size() - 2).join(QStringLiteral(" / "));
}

QString PresetLibrary::path() const
{
    return pathOf(m_current);
}

QString PresetLibrary::name() const
{
    return nameOf(m_current);
}

QString PresetLibrary::group() const
{
    return groupOf(m_current);
}

QString PresetLibrary::lastOffName() const
{
    return QFileInfo(m_lastOff).completeBaseName();
}
