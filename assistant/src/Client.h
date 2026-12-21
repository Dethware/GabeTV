#pragma once

#include <QStringList>

// The commands for the running service ("assistant help"). Returns the exit code.
int runClient(const QStringList &arguments);
