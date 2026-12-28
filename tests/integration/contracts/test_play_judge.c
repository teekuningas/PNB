#include "scenario_builder.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "ai/play_judge.h"
#include "ball_catch.h"
#include "ball_flight.h"
#include "fielding.h"
#include "simulate.h"
#include "rules_state.h"
#include "world.h"

/**
 * CONTRACT: the judge both controllers ask answers one question, "who is there first?", and answers it as the engine
 * will play it out.
 */

#define ON_FIRST 1
#define ON_SECOND 2

static BallClock ball_at_every_base_after(float ticks)
{
    BallClock clock = {0};
    for (int base = 0; base < BASE_COUNT; base++)
        clock.to[base].ticks = ticks;
    return clock;
}

static RunningPlan plan_with(const ScenarioContext* ctx, float ball_ticks, float koppi_ticks, int tries_left)
{
    BallClock clock = ball_at_every_base_after(ball_ticks);
    clock.koppi_ticks = koppi_ticks;
    return judge_running(
        ctx->state->match, ctx->state->field_positions, &clock, (BattingStake){.tries_left = tries_left}
    );
}

// The race is flown by the ball's own law and run at the men's own speed, so what it foretells is what happens: the
// man, the tick and whether it is a koppi.
int test_the_race_foretells_the_catch(void)
{
    static const Vector3D hits[] = {
        {0.05f, 0.06f, -0.38f}, {-0.12f, 0.02f, -0.55f}, {0.10f, 0.30f, -0.40f}, {0.0f, 0.45f, -0.35f}
    };
    int koppis = 0;
    for (int h = 0; h < 4; h++) {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        m->ball.location = (Vector3D){0.0f, 1.0f, 0.0f};
        launch_batted_ball(&m->ball, hits[h], FIELDERS_REACTION_TICKS);
        m->ball.holder = -1;
        m->catching.controlled_fielder = -1;

        BallMeeting meetings[ROSTER_SIZE];
        fielding_meetings(m, &ctx->state->field_positions->arena, meetings);
        const int begin = team_player_begin((m->batting_team + 1) % 2);
        int soonest = -1;
        for (int i = 0; i < ROSTER_SIZE; i++) {
            if (!player_is_fielding(m, begin + i)) continue;
            if (soonest == -1 || meetings[i].ticks < meetings[soonest].ticks) soonest = i;
        }
        int ticks = 0;
        bool landed = false;
        while (m->ball.holder == -1 && ticks < 1000) {
            simulate(m, ctx->state->field_positions, NO_FIELDER_ORDER);
            if (m->ball.holder == -1) landed = m->ball.flight_has_hit_ground;
            ticks++;
        }
        koppis += meetings[soonest].on_the_fly;
        ASSERT_EQ(begin + soonest, m->ball.holder, "the man the race names is the man who catches it");
        ASSERT(fabsf((float)ticks - meetings[soonest].ticks) <= 1.0f, "on the tick the race names");
        ASSERT_EQ(!meetings[soonest].on_the_fly, landed, "in the air when the race says so");
        cleanup_scenario(ctx);
    }
    ASSERT(koppis > 0 && koppis < 4, "both a koppi and a ground ball were among the hits");
    return TEST_PASSED;
}

int test_a_runner_goes_when_he_is_there_before_the_ball(void)
{
    ScenarioContext* ctx = create_scenario();
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    const float needs = runner_ticks_forward(ctx->state->match, ctx->state->field_positions, ON_FIRST);
    ASSERT(plan_with(ctx, needs + 1.0f, 0.0f, 3).goes[ON_FIRST], "he goes when he beats the ball by a tick");
    ASSERT(!plan_with(ctx, needs - 1.0f, 0.0f, 3).goes[ON_FIRST], "and stays when the ball beats him by one");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_a_koppi_keeps_runners_on_and_calls_them_back(void)
{
    ScenarioContext* ctx = create_scenario();
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    ASSERT(!plan_with(ctx, 1000.0f, 60.0f, 3).goes[ON_FIRST], "nobody leaves his base under a ball to be caught");
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.1f);
    ASSERT(!plan_with(ctx, 1000.0f, 60.0f, 3).goes[ON_FIRST], "and one already off it goes back");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// A base holds one: the man behind can only come if the man in front leaves.
int test_runners_are_weighed_together(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    const FieldPositions* field = ctx->state->field_positions;
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    place_runner_at_base(ctx, ON_SECOND, BASE_SECOND, 0.0f);
    RunningPlan both = plan_with(ctx, 1000.0f, 0.0f, 3);
    ASSERT(both.goes[ON_FIRST] && both.goes[ON_SECOND], "with time for both, both go");

    BallClock clock = ball_at_every_base_after(1000.0f);
    clock.to[BASE_THIRD].ticks = runner_ticks_forward(m, field, ON_SECOND) - 1.0f;
    const RunningPlan plan = judge_running(m, field, &clock, (BattingStake){.tries_left = 3});
    ASSERT(!plan.goes[ON_SECOND], "the lead man stays when the ball would beat him");
    ASSERT(!plan.goes[ON_FIRST], "and the man behind has nowhere to go");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}
