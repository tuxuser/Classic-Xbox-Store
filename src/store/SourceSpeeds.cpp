#include "store/SourceSpeeds.h"

namespace
{
const double kWeight = 0.3;   // of the newest segment in the average
const int kMinSamples = 3;    // before a source is judged
const double kMiB = 1024.0 * 1024.0;
}

namespace SourceSpeeds
{
Table::Table(size_t sources) : m_sources(sources) {}

void Table::record(Source source, Millis took, Bytes bytes)
{
    // A 0 ms sample comes from the clock's resolution, not from the server.
    if (source.index >= m_sources.size() || bytes.value <= 0 || took.value == 0) return;
    Average& a = m_sources[source.index];
    const double msPerMiB = took.value * kMiB / bytes.value;
    a.msPerMiB = a.samples == 0 ? msPerMiB : a.msPerMiB + kWeight * (msPerMiB - a.msPerMiB);
    ++a.samples;
}

void Table::drop(Source source)
{
    if (source.index < m_sources.size()) m_sources[source.index].dropped = true;
}

Source Table::choose(Source current) const
{
    if (current.index >= m_sources.size()) return current;
    const Average& here = m_sources[current.index];
    size_t best = m_sources.size();
    for (size_t i = 0; i < m_sources.size(); ++i)
        if (!m_sources[i].dropped && m_sources[i].samples >= kMinSamples &&
            (best == m_sources.size() || m_sources[i].msPerMiB < m_sources[best].msPerMiB))
            best = i;
    if (here.dropped) return Source{best < m_sources.size() ? best : 0};   // 0: the redirect target
    if (here.samples < kMinSamples || best == m_sources.size()) return current;
    return here.msPerMiB > 2 * m_sources[best].msPerMiB ? Source{best} : current;
}
}
