#pragma once

#include <stddef.h>

#include <vector>

// How long each download source takes per segment, and which one a connection
// should use: one late segment holds up the in-order inflater.
namespace SourceSpeeds
{
struct Source
{
    size_t index;   // into the fetcher's URL list
};

struct Millis
{
    unsigned value;
};

struct Bytes
{
    int value;
};

// An avoided source gets no new samples: connections return to it only when
// the source they moved to becomes more than twice as slow as its old average.
class Table
{
public:
    explicit Table(size_t sources);
    void record(Source source, Millis took, Bytes bytes);
    // After a failed fetch: never chosen again.
    void drop(Source source);
    // `current`, or the fastest source when `current` is dropped or more than twice as slow.
    Source choose(Source current) const;

private:
    struct Average
    {
        double msPerMiB = 0;
        int samples = 0;
        bool dropped = false;
    };
    std::vector<Average> m_sources;
};
}
