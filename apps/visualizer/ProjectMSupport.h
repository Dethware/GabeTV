#pragma once

#include <QStringList>

// What libprojectM needs from Qt, for the view and for the check (PresetCheck).

// projectM asks Qt's current context for GL functions, not a GL library of its own choosing.
void *glFunction(const char *name, void *);

// Warnings and errors projectM logs on this thread while one is alive. Around loading a
// preset, they are what went wrong with it: projectM doesn't fail a preset whose shader or
// equations don't compile, it puts in a plain default and logs it. Each message is its first
// line (some carry a whole shader's source).
class LoadLog
{
public:
    LoadLog();
    ~LoadLog();
    LoadLog(const LoadLog &) = delete;
    LoadLog &operator=(const LoadLog &) = delete;

    const QStringList &messages() const { return m_messages; }
    // The messages that mean the preset doesn't show as it was made: not images it didn't
    // find (Cream of the Crop names 16 that its texture pack lacks, in presets the viewer liked).
    static QStringList flaws(const QStringList &messages);

private:
    QStringList m_messages;
};
