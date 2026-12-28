#include "scenario_builder.h"
#include "world.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "game_frame.h"
#include "rules_pure/player_utils.h"

/**
 * CONTRACT: the CONTROL stage runs BEFORE execution, in the same tick.
 *
 * This knights the control-stage slice. `ai_update` used to sit third inside stage 2, *after*
 * the gate and actualizer (then `execute_actions`) had already run, so an intent the AI declared on frame N was not
 * consumed until frame N+1 — a one-frame input buffer that was an accident of call placement, never a design
 * (controller symmetry, law 1). That slice moved it into a CONTROL stage at the frame top beside
 * `action_invocations`, so both producers declare into the same settled end-of-previous-tick world and
 * both are consumed by the same frame's execution.
 *
 * The property is invisible to the determinism hash — 1a re-baselines that hash by design — and
 * invisible to the scenario tier, whose reduced pipeline (`simulate_frames`) omits the whole CONTROL
 * stage. So it needs its own assertion, and this test IS that assertion: it would have failed before
 * slice 1a and it goes red again the moment anyone moves the call back down the pipeline.
 *
 * The probe is the throw the next pitch waits for (§24): the lukkari has the ball and a field base has to have it
 * first, so the AI declares a throw on the first tick it is asked, and ONE production `update_game_frame` is enough to
 * tell "control before execution" from "control after execution".
 */
int test_control_stage_precedes_execution(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* match = ctx->state->match;

    give_ball_to_pitcher(ctx);

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx); // sets base_at_pitch_start from current positions

    ASSERT_EQ(12, match->ball.holder, "home catcher (idx 12) should hold the ball before the frame");

    int battingTeamIndex = get_batting_team_index(&ctx->state->rules->scoreboard);
    int catchingTeamIndex = (battingTeamIndex + 1) % 2;
    ASSERT_EQ(
        CONTROL_AI, (int)ctx->state->rules->scoreboard.teams[catchingTeamIndex].control,
        "the catching team must be AI-controlled, or no controller declares anything this frame"
    );

    ctx->state->rules->half_inning.pitch_rights = PITCH_RIGHTS_NEED_FIELD_BASE;

    // Nothing is declared yet — so the frame below cannot pass on a leftover intent.
    ASSERT_EQ(
        0, ctx->state->channels.catching.count, "no intent may be on the channel before the frame under test runs"
    );
    ASSERT_EQ(0, ctx->state->paused, "update_game_frame no-ops while paused");

    // ---- exactly ONE frame of the real production pipeline. No stage is called by hand.
    update_game_frame(ctx->state, &ctx->menu);

    // Had CONTROL run after execution, the declaration would be waiting on the channel and nobody would be throwing.
    ASSERT_EQ(
        CATCHING_ACTION_THROWING, (int)match->catching_action.kind, "the throw began on the tick it was declared"
    );
    ASSERT_EQ(BASE_FIRST, (int)match->catching_action.as.throw.target, "towards the base the rights are won at");
    ASSERT_EQ(0, ctx->state->channels.catching.count, "and the channel is empty at the tick's end");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
