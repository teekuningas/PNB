#include "all_unit.h"
#include "running.h"
#include "field.h"
#include "test_helpers.h"
#include <math.h>

#define TOP_SPEED(rating) (RUN_SPEED + RUN_SPEED_ATTR_STEP * (float)((rating) - 3))
#define SECONDS(ticks) ((ticks) / 50.0f)

// The law foretells the step: walking it tick by tick ends where running_metres says, when running_ticks says.
int test_running_law_foretells_the_steps(void)
{
    const float starts[] = {0.0f, 0.05f, 0.1f, TOP_SPEED(3)};
    for (int s = 0; s < 4; s++) {
        float speed = starts[s];
        float metres = 0.0f;
        for (int tick = 1; tick <= 150; tick++) {
            speed = running_speed_next(speed, TOP_SPEED(3));
            metres += speed;
            ASSERT_FLOAT_EQ(metres, running_metres(starts[s], TOP_SPEED(3), (float)tick), 1e-3f, "so far, so long");
            ASSERT_FLOAT_EQ((float)tick, running_ticks(starts[s], TOP_SPEED(3), metres), 0.02f, "and so long, so far");
        }
        ASSERT_FLOAT_EQ(TOP_SPEED(3), speed, 1e-6f, "he ends at his top speed");
    }
    ASSERT_FLOAT_EQ(0.0f, running_ticks(0.0f, TOP_SPEED(3), -1.0f), 1e-6f, "he who is there needs no time");
    return TEST_PASSED;
}

// The speeds are a league's 30 m test times: 4.2 s, 3.9 s and 3.6 s for ratings 1, 3 and 5. In the test he starts 0.7 m
// behind the first gate, which is an assumption about how it is run.
int test_running_gives_the_times_of_a_30_m_test(void)
{
    const float behind = 0.7f;
    const struct {
        int rating;
        float seconds;
    } runners[] = {{1, 4.2f}, {3, 3.9f}, {5, 3.6f}};
    for (int i = 0; i < 3; i++) {
        const float top = TOP_SPEED(runners[i].rating);
        const float ticks = running_ticks(0.0f, top, 30.0f + behind) - running_ticks(0.0f, top, behind);
        ASSERT_FLOAT_EQ(runners[i].seconds, SECONDS(ticks), 0.06f, "a league player's time");
    }
    return TEST_PASSED;
}

int test_running_a_turn_keeps_what_goes_the_new_way(void)
{
    ASSERT_FLOAT_EQ(0.15f, running_speed_toward(0.0f, -0.15f, 0.0f, -7.0f), 1e-6f, "straight on he loses nothing");
    ASSERT_FLOAT_EQ(0.0f, running_speed_toward(0.0f, -0.15f, 3.0f, 0.0f), 1e-6f, "square to it, everything");
    ASSERT_FLOAT_EQ(0.0f, running_speed_toward(0.0f, -0.15f, 0.0f, 2.0f), 1e-6f, "and turning round he starts anew");
    ASSERT_FLOAT_EQ(0.15f * sqrtf(0.5f), running_speed_toward(0.0f, -0.15f, 1.0f, -1.0f), 1e-6f, "halfway, a part");
    ASSERT_FLOAT_EQ(0.0f, running_speed_toward(0.1f, 0.1f, 0.0f, 0.0f), 1e-6f, "nowhere to go is no speed");
    return TEST_PASSED;
}
