#pragma once

#include "store/SettingsFile.h"

// How many download connections and buffered segments fit in free memory.
namespace ConnectionPlan
{
const int kMaxAhead = 32;   // slots in the installer's segment ring

struct FreeMemory
{
    int megabytes;
};

struct Plan
{
    int connections;     // at most the chosen count
    int segmentsAhead;   // at least `connections`: each holds one while fetching
};

Plan plan(SettingsFile::Connections chosen, FreeMemory free);
}
