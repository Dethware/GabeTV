#pragma once

// Turns down what the machine plays, except the assistant's own voice, while someone speaks
// into the remote and while they are answered. Through pw-dump and pw-cli.
//
// Per program, not on the output: HDMI has no volume of its own, and PipeWire leaves the
// output's to it, so changing that is heard by nobody.
//
// What changes is a stream's softVolumes, the volume PipeWire applies, and not its
// channelVolumes, the one a program or the user sets. PipeWire's session manager remembers
// only the second, so nothing can stay turned down for good, and restore() needs no memory of
// what was before.
class SoundDip
{
public:
    // Again, during a dip: also what began to play since.
    void lower();
    // Also after a dip by another process (assistant.service runs one when the service ends).
    void restore();
};
