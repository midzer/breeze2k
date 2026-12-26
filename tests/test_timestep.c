#include "platform/timestep.h"
#include "test.h"

static int run(double hz, int frames, int *most) {
    Timestep t = {0};
    int total = 0;
    *most = 0;
    for (int i = 0; i < frames; i++) {
        /* +-1% timer noise */
        int n = timestep_advance(&t, (1 + (i % 3 - 1) * 0.01) / hz);
        if (n > *most) *most = n;
        total += n;
    }
    return total;
}

int main(void) {
    int most;
    CHECK_EQ(run(60, 600, &most), 600);
    CHECK_EQ(most, 1);
    CHECK_EQ(run(59.94, 600, &most), 600);
    CHECK_EQ(most, 1);
    int at144 = run(144, 1440, &most);
    CHECK(at144 >= 599 && at144 <= 600);
    CHECK_EQ(most, 1);
    int at30 = run(30, 300, &most);
    CHECK(at30 >= 599 && at30 <= 600);
    Timestep stalled = {0};
    CHECK_EQ(timestep_advance(&stalled, 10), MAX_TICKS_PER_FRAME);
    CHECK_EQ(timestep_advance(&stalled, 1.0 / 60), 1);
    return test_failures;
}
