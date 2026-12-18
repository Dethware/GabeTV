#pragma once

#include <QPointer>
#include <QQuickFramebufferObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "SoundCapture.h"

// libprojectM drawing into a Qt Quick item: one preset at a time, fed with the sound.
//
// projectM draws into the item's framebuffer on Qt Quick's render thread, with Qt's own GL
// context (the window must be on the OpenGL backend: main.cpp). Changing `preset` loads that
// file; the change is a soft transition of `transitionSeconds` (0: a cut). projectM never changes
// presets by itself: when to change is up to the program (DEVELOPMENT.md, "Changing presets").
class VisualizerView : public QQuickFramebufferObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(SoundCapture *sound READ sound WRITE setSound NOTIFY soundChanged)
    // A .milk file (absolute).
    Q_PROPERTY(QString preset READ preset WRITE setPreset NOTIFY presetChanged)
    Q_PROPERTY(double transitionSeconds READ transitionSeconds WRITE setTransitionSeconds NOTIFY transitionSecondsChanged)
    // Where presets look for the images they name.
    Q_PROPERTY(QString texturesFolder READ texturesFolder WRITE setTexturesFolder NOTIFY texturesFolderChanged)
    // Drawing frame after frame; false holds the last frame (while not on screen).
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)

public:
    explicit VisualizerView(QQuickItem *parent = nullptr);

    Renderer *createRenderer() const override;

    SoundCapture *sound() const { return m_sound; }
    void setSound(SoundCapture *sound);
    QString preset() const { return m_preset; }
    void setPreset(const QString &preset);
    double transitionSeconds() const { return m_transitionSeconds; }
    void setTransitionSeconds(double seconds);
    QString texturesFolder() const { return m_texturesFolder; }
    void setTexturesFolder(const QString &folder);
    bool running() const { return m_running; }
    void setRunning(bool running);

    // From the renderer thread (synchronize); queued onto the item's thread.
    void reportProblem(const QString &preset, const QString &message, bool shown);

signals:
    void soundChanged();
    void presetChanged();
    void transitionSecondsChanged();
    void texturesFolderChanged();
    void runningChanged();
    // projectM couldn't load the preset; what was shown stays.
    void presetFailed(const QString &preset, const QString &message);
    // projectM loaded it, but put plain defaults in place of parts that didn't compile (a
    // shader, equations) or images it didn't find: it shows, not as it was made.
    void presetFlawed(const QString &preset, const QString &message);

private:
    QPointer<SoundCapture> m_sound;
    QString m_preset;
    double m_transitionSeconds = 3.0;
    QString m_texturesFolder;
    bool m_running = true;
};
