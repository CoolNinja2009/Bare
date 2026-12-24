/* test_place.c: anchored windows on monitors (src/place.c), no window needed. */
#include "bare_test.h"
#include "../src/place.h"

static const BareMonitorInfo two[2] = {
    { 11, -1920, 0, 1920, 1080, -1920, 0, 1920, 1040, 1.0f, 60, false },
    { 22, 0, 0, 2560, 1440, 0, 0, 2560, 1392, 1.5f, 165, true },
};

TEST(a_monitor_that_is_away_gives_the_primary) {
    CHECK(bare__place_monitor(two, 2, 11) == &two[0]);
    CHECK(bare__place_monitor(two, 2, 0) == &two[1]);
    CHECK(bare__place_monitor(two, 2, 99) == &two[1]);
    CHECK(bare__place_monitor(two, 0, 11) == NULL);
}

TEST(anchors_use_the_monitors_scale_and_work_area) {
    int r[4];
    BarePlace p = { .anchored = true, .anchor = BARE_TOP, .y = 8, .w = 900, .h = 48 };
    bare__place(&p, &two[1], 1, r);
    CHECK((r[2]) == (1350)); CHECK((r[3]) == (72));
    CHECK((r[0]) == ((2560 - 1350) / 2)); CHECK((r[1]) == (12));
    p = (BarePlace){ .anchor = BARE_BOTTOM_RIGHT, .x = -10, .y = -10, .w = 100, .h = 50 };
    bare__place(&p, &two[0], 1, r);
    CHECK((r[0]) == (-110)); CHECK((r[1]) == (1040 - 60));
    p.over_taskbar = true;
    bare__place(&p, &two[0], 1, r);
    CHECK((r[1]) == (1080 - 60));
    p = (BarePlace){ .anchor = BARE_MIDDLE, .w = 100, .h = 100 };
    bare__place(&p, &two[0], 2, r);
    CHECK((r[0]) == (-1920 + 860)); CHECK((r[2]) == (200));
}

int main(void) {
    RUN(a_monitor_that_is_away_gives_the_primary);
    RUN(anchors_use_the_monitors_scale_and_work_area);
    return test_report();
}
