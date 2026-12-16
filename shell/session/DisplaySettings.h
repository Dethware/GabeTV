#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

// User-configured UI scale multiplier in ~/.config/tvshell/tvshell.conf ([display] scale),
// read at startup by scaleToScreen() in the shell and its own Qt apps. Changing it requires
// restarting the shell (exit code 75, same as a resolution change).
class DisplaySettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Multiplier on top of the screen-height scale (1.0 = default).
    Q_PROPERTY(double scale READ scale WRITE setScale NOTIFY scaleChanged)
    // True when scale differs from the value the shell started with.
    Q_PROPERTY(bool restartNeeded READ restartNeeded NOTIFY scaleChanged)

public:
    static constexpr int RestartExitCode = 75;

    explicit DisplaySettings(QObject *parent = nullptr);

    double scale() const { return m_scale; }
    void setScale(double scale);
    bool restartNeeded() const;

    // Exits with RestartExitCode if the scale changed, letting systemd restart the shell.
    Q_INVOKABLE void applyIfNeeded() const;

signals:
    void scaleChanged();

private:
    double m_initialScale = 1.0;
    double m_scale = 1.0;
};
