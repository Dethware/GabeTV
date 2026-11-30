#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QQmlParserStatus>
#include <QtQml/qqmlregistration.h>

// Every preset of the packs, the viewer's marks on them, and which one is shown
// (DEVELOPMENT.md, "Presets and marks").
//
// A preset is good (shown when the visualizer changes by itself), off (never shown), broken
// (projectM can't load it; marked by the program) or unmarked. The marks are kept in
// `marksFile`, written on every change. Two ways of going through them one by one: `good`,
// the good ones in a shuffled order, and `all`, everything not off or broken, unmarked ones
// first. And the browser's order (browseOrder()), folder by folder. What the check
// (PresetCheck) found, in `checksFile`, leaves nothing out: it puts the doubtful ones later.
class PresetLibrary : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    // Mode and Mark both have Good: in QML only as PresetLibrary.Mode.Good, PresetLibrary.Mark.Good.
    Q_CLASSINFO("RegisterEnumClassesUnscoped", "false")

    // The folder with one folder per pack, and the file with the marks.
    Q_PROPERTY(QString presetsFolder READ presetsFolder WRITE setPresetsFolder NOTIFY presetsFolderChanged)
    Q_PROPERTY(QString marksFile READ marksFile WRITE setMarksFile NOTIFY marksFileChanged)
    Q_PROPERTY(QString checksFile READ checksFile WRITE setChecksFile NOTIFY checksFileChanged)

    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(int count READ count NOTIFY marksChanged)
    Q_PROPERTY(int goodCount READ goodCount NOTIFY marksChanged)
    Q_PROPERTY(int offCount READ offCount NOTIFY marksChanged)
    // How many `all` goes through.
    Q_PROPERTY(int everythingCount READ everythingCount NOTIFY marksChanged)
    // Goes up with every change of a mark: for bindings on markOf() and the like.
    Q_PROPERTY(int revision READ revision NOTIFY marksChanged)

    // The shown preset: its file (absolute), its name, where it is in its pack
    // ("Particles / Grid"), and its mark.
    Q_PROPERTY(QString path READ path NOTIFY currentChanged)
    Q_PROPERTY(QString name READ name NOTIFY currentChanged)
    Q_PROPERTY(QString group READ group NOTIFY currentChanged)
    Q_PROPERTY(Mark mark READ mark NOTIFY markChanged)

    // The last preset turned off, while it can be turned on again (undoOff).
    Q_PROPERTY(QString lastOffName READ lastOffName NOTIFY lastOffChanged)

public:
    enum class Mode { Good, All };
    Q_ENUM(Mode)
    enum class Mark { None, Good, Off, Broken };
    Q_ENUM(Mark)

    explicit PresetLibrary(QObject *parent = nullptr);

    // Every preset under `folder`, relative to it, sorted.
    static QList<QString> find(const QString &folder);

    void classBegin() override {}
    // Both files are known: the marks are read, and the first preset is chosen.
    void componentComplete() override;

    QString presetsFolder() const { return m_presetsFolder; }
    void setPresetsFolder(const QString &folder);
    QString marksFile() const { return m_marksFile; }
    void setMarksFile(const QString &file);
    QString checksFile() const { return m_checksFile; }
    void setChecksFile(const QString &file);

    Mode mode() const { return m_mode; }
    void setMode(Mode mode);
    int count() const { return int(m_presets.size()); }
    int goodCount() const { return int(m_good.size()); }
    int offCount() const { return int(m_off.size()); }
    int everythingCount() const;
    int revision() const { return m_revision; }

    QString path() const;
    QString name() const;
    QString group() const;
    Mark mark() const { return markOf(m_current); }
    QString lastOffName() const;

    // The next and the previous preset of the current way through them.
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    // The shown one good, or not any more.
    Q_INVOKABLE void toggleGood();
    // The shown one off, and on to the next one.
    Q_INVOKABLE void turnOff();
    Q_INVOKABLE void undoOff();
    // projectM couldn't load it (path as `path`). Moving on from it is the caller's.
    Q_INVOKABLE void markBroken(const QString &path, const QString &message);

    // For the browser: presets by their name under the presets folder ("cream-of-the-crop/...").
    // Everything not off or broken, folder by folder; in each folder the ones the check found
    // nothing against first, then the flashing ones, then those projectM shows with parts
    // replaced. Asked for when the browser opens, so places stay put while it is open.
    Q_INVOKABLE QStringList browseOrder() const;
    // Shows this one, outside the ways through them (the browser's full view).
    Q_INVOKABLE void showPreset(const QString &preset);
    Q_INVOKABLE void toggleGoodOf(const QString &preset);
    Q_INVOKABLE void setOff(const QString &preset, bool off);
    Q_INVOKABLE Mark markOf(const QString &preset) const;
    Q_INVOKABLE QString pathOf(const QString &preset) const;
    Q_INVOKABLE QString nameOf(const QString &preset) const;
    // Where it is in its pack, without the pack: "Particles / Grid".
    Q_INVOKABLE QString groupOf(const QString &preset) const;
    // What the check found against it: "", "flashing", "problems" or "failed".
    Q_INVOKABLE QString doubtOf(const QString &preset) const;

signals:
    void presetsFolderChanged();
    void marksFileChanged();
    void checksFileChanged();
    void modeChanged();
    void marksChanged();
    void currentChanged();
    void markChanged();
    void lastOffChanged();

private:
    void scan();
    void loadMarks();
    void loadChecks();
    void saveMarks() const;
    void buildOrder();
    bool fits(const QString &preset) const;
    void show(const QString &preset);
    void marksEdited();
    // How doubtful the check found it: 0 for nothing against it, more for worse.
    int doubt(const QString &preset) const;

    QString m_presetsFolder;
    QString m_marksFile;
    QString m_checksFile;
    Mode m_mode = Mode::Good;

    // Paths relative to the presets folder, starting with the pack's folder.
    QList<QString> m_presets;
    QSet<QString> m_good;
    QSet<QString> m_off;
    QHash<QString, QString> m_broken; // the preset, and projectM's message
    struct Check
    {
        QString doubt; // as doubtOf()
        double jumps = 0;
    };
    QHash<QString, Check> m_checks;
    int m_revision = 0;

    // The way through the presets of the current mode, and where in it we are.
    QList<QString> m_order;
    int m_position = -1;
    QString m_current;
    QString m_lastOff;
};
