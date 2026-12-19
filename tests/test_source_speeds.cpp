#include "store/SourceSpeeds.h"

#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            failures++;                                                            \
        }                                                                          \
    } while (0)

using SourceSpeeds::Source;

static const int kMiB = 1024 * 1024;

static void record(SourceSpeeds::Table& t, size_t source, unsigned ms, int times = 3)
{
    for (int i = 0; i < times; ++i) t.record(Source{source}, SourceSpeeds::Millis{ms}, SourceSpeeds::Bytes{kMiB});
}

static void stays_while_no_source_is_twice_as_slow()
{
    SourceSpeeds::Table t(3);
    record(t, 0, 4000);
    record(t, 1, 2500);
    record(t, 2, 2100);
    CHECK(t.choose(Source{0}).index == 0);
    CHECK(t.choose(Source{1}).index == 1);
    CHECK(t.choose(Source{2}).index == 2);
}

// Measured on the host: an overloaded mirror took 2.6 to 10 s per segment, the others 0.16 to 0.19 s.
static void moves_off_a_source_more_than_twice_as_slow()
{
    SourceSpeeds::Table t(3);
    record(t, 0, 9000);
    record(t, 1, 3000);
    record(t, 2, 2800);
    CHECK(t.choose(Source{0}).index == 2);
    CHECK(t.choose(Source{2}).index == 2);
}

static void waits_for_three_samples_of_both()
{
    SourceSpeeds::Table t(2);
    record(t, 0, 9000, 2);
    record(t, 1, 1000);
    CHECK(t.choose(Source{0}).index == 0);
    t.record(Source{0}, SourceSpeeds::Millis{9000}, SourceSpeeds::Bytes{kMiB});
    CHECK(t.choose(Source{0}).index == 1);

    SourceSpeeds::Table u(2);
    record(u, 0, 9000);
    record(u, 1, 1000, 2);
    CHECK(u.choose(Source{0}).index == 0);
}

// The last segment of a file is shorter: its time counts per MiB.
static void scales_short_segments_to_a_mebibyte()
{
    SourceSpeeds::Table t(2);
    record(t, 0, 3000);
    // 300 ms per 1/8 MiB is 2400 ms per MiB: close to source 0, so nobody moves.
    for (int i = 0; i < 3; ++i) t.record(Source{1}, SourceSpeeds::Millis{300}, SourceSpeeds::Bytes{kMiB / 8});
    CHECK(t.choose(Source{0}).index == 0);
    CHECK(t.choose(Source{1}).index == 1);
}

// Recent segments weigh more than old ones.
static void weighs_recent_segments_more()
{
    SourceSpeeds::Table t(2);
    record(t, 0, 9000);
    record(t, 1, 2000);
    CHECK(t.choose(Source{0}).index == 1);
    record(t, 0, 2000, 8);
    CHECK(t.choose(Source{0}).index == 0);
}

// A source whose fetch failed is never chosen again, however fast it was.
static void never_returns_to_a_failed_source()
{
    SourceSpeeds::Table t(2);
    record(t, 0, 9000);
    record(t, 1, 1000);
    t.drop(Source{1});
    CHECK(t.choose(Source{0}).index == 0);
}

// Connections still on a dropped source move to the fastest remaining one, or the redirect.
static void leaves_a_dropped_source()
{
    SourceSpeeds::Table t(3);
    record(t, 0, 3000);
    record(t, 1, 1000);
    record(t, 2, 2000);
    t.drop(Source{1});
    CHECK(t.choose(Source{1}).index == 2);

    SourceSpeeds::Table fresh(2);
    fresh.drop(Source{1});
    CHECK(fresh.choose(Source{1}).index == 0);
}

// A 0 ms sample (a coarse clock) would make every other source look infinitely slower.
static void ignores_zero_millisecond_samples()
{
    SourceSpeeds::Table t(2);
    record(t, 0, 3000);
    record(t, 1, 0);
    CHECK(t.choose(Source{0}).index == 0);
}

static void ignores_unknown_sources()
{
    SourceSpeeds::Table t(2);
    record(t, 5, 1000);
    t.drop(Source{5});
    CHECK(t.choose(Source{5}).index == 5);
}

int main()
{
    stays_while_no_source_is_twice_as_slow();
    moves_off_a_source_more_than_twice_as_slow();
    waits_for_three_samples_of_both();
    scales_short_segments_to_a_mebibyte();
    weighs_recent_segments_more();
    never_returns_to_a_failed_source();
    leaves_a_dropped_source();
    ignores_zero_millisecond_samples();
    ignores_unknown_sources();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else printf("test_source_speeds: ok\n");
    return failures ? 1 : 0;
}
