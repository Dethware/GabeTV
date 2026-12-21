#pragma once

#include "Words.h"

// What someone who says "Open the weather", "Play Ring Fit" or just "Photos" wants opened.
struct OpenRequest
{
    // One of the names given; empty: nothing to open.
    QString name;
    // They asked for something to be opened, but it isn't clear what: what to tell them.
    QString problem;
};

// `names`: what can be opened. A name needn't be complete ("Cyberpunk" for "Cyberpunk 2077")
// or quite right ("deaf trash"), as long as the sentence asks for it to be opened; without
// such a verb the whole of what was said has to be the name.
OpenRequest findOpenRequest(const QString &text, const QList<Words::Entry> &names);
