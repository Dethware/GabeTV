#pragma once

#include <QString>

// Turns the machine's sound down while someone speaks into the remote: the volume of the
// default output, so it holds for every program. Through wpctl.
//
// The volume to go back to is in a file from before the sound goes down until it is back up:
// PipeWire remembers an output's volume across restarts, so whatever ends the service in
// between, the next restore() still brings it back (assistant.service runs one).
class SoundDip
{
public:
    void lower();
    // Does nothing if the sound isn't down.
    void restore();
};
