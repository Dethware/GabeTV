#pragma once

#include <QString>

// `visualizer --check`: every preset loaded and drawn for a few seconds without a window, to
// find the ones not worth showing (DEVELOPMENT.md, "The check").
//
// It draws offscreen at a small size, on a clock of its own (as fast as the GPU goes), to a
// made-up beat, each preset from black. For each it writes one line of JSON to `results`:
//
//   preset      the path under the presets folder
//   failed      projectM couldn't load it: its message (nothing else then)
//   problems    what projectM logged loading it (a shader or equations replaced by plain
//               defaults, images not found)
//   loadMs      how long loading took (compiling its shaders)
//   brightness  the mean brightness, 0 to 1, from the first second on
//   motion      how much of the picture changes from frame to frame, 0 to 1, on average
//   jumps       how often a second the whole picture's brightness jumps by a tenth or more
//
// Only measurements: which of them keep a preset out is the library's (PresetLibrary).
// Presets already in `results` are skipped, so a stopped check goes on where it was.
struct PresetCheck
{
    QString presetsFolder;
    QString texturesFolder;
    QString results;
    // At most this many presets this time; 0 for all.
    int limit = 0;

    int run() const;
};
