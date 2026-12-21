#pragma once

#include "Voice.h"

#include <QObject>

class QProcess;

// Plays speech on the default output, through PipeWire's pw-cat.
class Player : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~Player() override;

    // Replaces what is playing.
    void play(const Speech &speech);
    // At once, without finished().
    void stop();

signals:
    // Played to the end, or it couldn't be played.
    void finished();

private:
    QProcess *m_process = nullptr;
};
