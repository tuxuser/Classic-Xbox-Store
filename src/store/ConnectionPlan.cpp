#include "store/ConnectionPlan.h"

#include <algorithm>

namespace
{
const int kKeepFreeMB = 12;          // for the rest of the store
const int kFixedMB = 4;              // disk buffer and zlib
const int kSegmentKB = 1024;
const int kPerConnectionKB = 192;    // thread stack (128 KB) and TLS state
}

namespace ConnectionPlan
{
Plan plan(SettingsFile::Connections chosen, FreeMemory free)
{
    const int budgetKB = (free.megabytes - kKeepFreeMB - kFixedMB) * 1024;
    // At least one connection, so a download without memory fails on its allocation.
    const int connections = std::max(1, std::min(chosen.count(), budgetKB / (kSegmentKB + kPerConnectionKB)));
    const int ahead = (budgetKB - connections * kPerConnectionKB) / kSegmentKB;
    return {connections, std::max(connections, std::min(kMaxAhead, ahead))};
}
}
