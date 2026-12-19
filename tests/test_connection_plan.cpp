#include "store/ConnectionPlan.h"

#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            failures++;                                                            \
        }                                                                          \
    } while (0)

static ConnectionPlan::Plan plan(const char* chosen, int freeMB)
{
    return ConnectionPlan::plan(*SettingsFile::Connections::parse(chosen), ConnectionPlan::FreeMemory{freeMB});
}

// 42 MB is what the console had free during an install.
static void fits_the_chosen_count_when_memory_allows()
{
    const auto p = plan("16", 42);
    CHECK(p.connections == 16 && p.segmentsAhead == 23);
    const auto low = plan("4", 42);
    CHECK(low.connections == 4 && low.segmentsAhead == 25);
}

static void uses_fewer_connections_than_chosen_when_memory_is_short()
{
    const auto p = plan("32", 42);
    CHECK(p.connections == 21 && p.segmentsAhead == 22);
    const auto tight = plan("16", 20);
    CHECK(tight.connections == 3 && tight.segmentsAhead == 3);
}

static void stops_at_the_segment_slots()
{
    const auto p = plan("32", 64);
    CHECK(p.connections == 32 && p.segmentsAhead == ConnectionPlan::kMaxAhead);
}

// Too little memory for one segment: one connection, whose allocation then fails visibly.
static void keeps_one_connection_without_memory()
{
    const auto p = plan("16", 10);
    CHECK(p.connections == 1 && p.segmentsAhead == 1);
}

int main()
{
    fits_the_chosen_count_when_memory_allows();
    uses_fewer_connections_than_chosen_when_memory_is_short();
    stops_at_the_segment_slots();
    keeps_one_connection_without_memory();
    if (failures) fprintf(stderr, "%d failures\n", failures);
    else printf("test_connection_plan: ok\n");
    return failures ? 1 : 0;
}
