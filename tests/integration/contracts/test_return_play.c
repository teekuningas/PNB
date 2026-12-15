#include "all_contracts.h"
#include "action_invocations.h"
#include "field_layout.h"
#include "game_reset.h"
#include "intent_channel.h"
#include "return_play.h"
#include "rules_pure/player_utils.h"
#include "rules_state.h"
#include "scenario_builder.h"
#include "test_helpers.h"
#include "vector_math.h"
#include <math.h>
#include <string.h>

static void clone_world(const ScenarioContext* src, ScenarioContext* dst)
{
    *dst->state->match = *src->state->match;
    *dst->state->rules = *src->state->rules;
    *dst->state->game_conclusion = *src->state->game_conclusion;
    dst->state->channels = (IntentChannels){0};
    dst->state->tick_facts = (TickFacts){0};
    dst->state->tick_refusals = (TickRefusals){0};
    dst->state->announcement = EVENT_NONE;
}

static int worlds_byte_identical(const ScenarioContext* a, const ScenarioContext* b)
{
    return memcmp(a->state->match, b->state->match, sizeof(MatchSession)) == 0 &&
           memcmp(a->state->rules, b->state->rules, sizeof(GameRulesState)) == 0;
}

/**
 * CONTRACT: A walked foul return and a skipped foul return reach the exact same byte-identical
 * MatchSession + GameRulesState (including rng_seed), preserve kaari home_locations (no musical
 * chairs), and move every displaced body smoothly without ping-ponging.
 */
int test_foul_return_walked_and_skipped_reach_identical_world(void)
{
    ScenarioContext* walked = create_scenario();
    ScenarioContext* skipped = create_scenario();

    MatchSession* m = walked->state->match;
    GameRulesState* r = walked->state->rules;
    const FieldPositions* field = walked->state->field_positions;

    // Establish a clean half-inning baseline with known kaari home_locations.
    reset_for_new_half_inning(m, field, walked->state->match_rosters, r);
    Vector3D kaari_before[PLAYERS_IN_TEAM + JOKER_COUNT];
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        kaari_before[i] = m->players[i].body.home_location;
    }

    // Batter 0 at plate, runner 1 on 1st; snapshot pitch start, then displace everyone as if a foul was hit.
    setup_batter_at_home(walked, 0);
    m->players[0].body.home_location = kaari_before[0];
    place_runner_at_base(walked, 1, BASE_FIRST, 0.0f);
    m->players[1].body.home_location = kaari_before[1];
    initialize_referee_from_physical_state(walked);
    snapshot_pitch_start_state(walked);

    // Displace batter, runner, and two fielders mid-play; ball bounces foul behind home.
    m->players[0].body.location = (Vector3D){-10.0f, BALL_HEIGHT_WITH_PLAYER, -11.0f};
    m->players[1].body.location = (Vector3D){4.0f, BALL_HEIGHT_WITH_PLAYER, -34.0f};
    m->players[14].body.location = (Vector3D){18.0f, BALL_HEIGHT_WITH_PLAYER, -26.0f};
    m->players[19].body.location = (Vector3D){-26.0f, BALL_HEIGHT_WITH_PLAYER, -58.0f};
    m->ball.holder = -1;
    m->ball.location = (Vector3D){0.0f, 0.0f, 10.0f};
    m->ball.on_ground = 1;
    m->ball.moving = 0;
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    m->events.ball_hit_ground = 1;

    // Tick 1: referee detects foul and consolidation starts RETURN_FOUL.
    simulate_frames(walked, 1);
    ASSERT_EQ(FOUL_STATE_DETECTED, (int)r->referee.foul_state, "foul detected");
    ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "foul return started on detection tick");

    // Fork identical worlds at the start of the return.
    clone_world(walked, skipped);

    // Path A: walk the return to completion, checking monotonic progress (no ping-pong) during walking.
    int walk_ticks = 0;
    int saw_walking = 0;
    float prev_dist_batter = 1e9f;
    float prev_dist_fielder = 1e9f;
    for (int t = 0; t < 700 && r->referee.foul_state != FOUL_STATE_NONE; t++) {
        simulate_frames(walked, 1);
        walk_ticks++;
        if (m->return_play.kind == RETURN_FOUL && m->return_play.walking && !m->return_play.has_waypoint[0]) {
            saw_walking = 1;
            float d0 = vec3_distance_xz(&m->players[0].body.location, &m->return_play.target_location[0]);
            ASSERT(
                d0 <= prev_dist_batter + 1e-4f, "batter distance to ready spot decreases monotonically (no ping-pong)"
            );
            prev_dist_batter = d0;
        }
        if (m->return_play.kind == RETURN_FOUL && m->return_play.walking && !m->return_play.has_waypoint[19]) {
            float d19 = vec3_distance_xz(&m->players[19].body.location, &m->return_play.target_location[19]);
            ASSERT(d19 <= prev_dist_fielder + 1e-4f, "fielder distance to post decreases monotonically (no ping-pong)");
            prev_dist_fielder = d19;
        }
    }
    ASSERT_EQ(FOUL_STATE_NONE, (int)r->referee.foul_state, "walked foul return finishes cleanly");
    ASSERT_EQ(RETURN_NONE, (int)m->return_play.kind, "return_play cleared after foul reset");
    ASSERT_EQ(1, (int)walked->state->tick_facts.return_completed_smoothly, "walked foul marks smooth return");
    ASSERT_EQ(1, saw_walking, "bodies walked back during foul return");
    ASSERT(walk_ticks > 40, "foul return took real hold + walk ticks rather than instant teleport");

    // Kaari home_locations must be preserved verbatim (no musical chairs on fouls).
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        ASSERT_FLOAT_EQ(kaari_before[i].x, m->players[i].body.home_location.x, 1e-6f, "kaari x preserved on foul");
        ASSERT_FLOAT_EQ(kaari_before[i].z, m->players[i].body.home_location.z, 1e-6f, "kaari z preserved on foul");
    }

    // Path B: skip on the very first tick of the return.
    intent_push(&skipped->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(skipped, 1);
    ASSERT_EQ(
        FOUL_STATE_NONE, (int)skipped->state->rules->referee.foul_state, "skipped foul return finishes in 1 tick"
    );
    ASSERT_EQ(RETURN_NONE, (int)skipped->state->match->return_play.kind, "skipped foul clears return_play");
    ASSERT_EQ(0, (int)skipped->state->tick_facts.return_completed_smoothly, "skipped foul triggers a clean camera cut");

    ASSERT(worlds_byte_identical(walked, skipped), "walked and skipped foul returns reach byte-identical World");

    cleanup_scenario(walked);
    cleanup_scenario(skipped);
    return TEST_PASSED;
}

/**
 * CONTRACT: A walked side-change crossing and a skipped side-change reach the exact same
 * byte-identical World (including rng_seed and kaari layout), and every arriving player is
 * already standing at their post-swap (x, z) coordinate on the final tick before swap (zero pop).
 */
int test_side_change_return_walked_and_skipped_reach_identical_world(void)
{
    ScenarioContext* walked = create_scenario();
    ScenarioContext* skipped = create_scenario();

    MatchSession* m = walked->state->match;
    GameRulesState* r = walked->state->rules;
    const FieldPositions* field = walked->state->field_positions;

    reset_for_new_half_inning(m, field, walked->state->match_rosters, r);
    initialize_referee_from_physical_state(walked);

    // Scatter a few runners and fielders, then trigger a same-period 3rd-out side change (inning 0 -> 1).
    m->players[1].body.location = field->first_base_run;
    m->players[14].body.location = (Vector3D){12.0f, BALL_HEIGHT_WITH_PLAYER, -35.0f};
    r->half_inning.outs = 3;
    simulate_frames(walked, 1);

    ASSERT_EQ(END_INNING_STATE_DETECTED, (int)r->referee.end_of_inning_state, "side change detected");
    ASSERT_EQ(RETURN_SIDE_CHANGE, (int)m->return_play.kind, "same-period end enters RETURN_SIDE_CHANGE");
    ASSERT_EQ(1, m->return_play.has_next_home_locations, "side change pre-rolls incoming kaari once");

    clone_world(walked, skipped);

    // Walk to completion; capture arriving positions right before the swap commits.
    Vector3D pre_swap_loc[2 * PLAYERS_IN_TEAM + JOKER_COUNT];
    int captured_pre_swap = 0;
    for (int t = 0; t < 1000 && r->referee.end_of_inning_state != END_INNING_STATE_NONE; t++) {
        for (int i = 0; i < 2 * PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            pre_swap_loc[i] = m->players[i].body.location;
        }
        captured_pre_swap = 1;
        simulate_frames(walked, 1);
    }
    ASSERT_EQ(1, captured_pre_swap, "observed ticks during side-change crossing");
    ASSERT_EQ(END_INNING_STATE_NONE, (int)r->referee.end_of_inning_state, "walked side change finishes cleanly");
    ASSERT_EQ(1, r->scoreboard.inning, "inning advanced on side change");
    ASSERT_EQ(RETURN_NONE, (int)m->return_play.kind, "return_play cleared after side change");
    ASSERT_EQ(1, (int)walked->state->tick_facts.return_completed_smoothly, "walked side change is seamless");

    // Verify seamless crossing: every departing regular reached its exact post-swap defensive post,
    // and every departing fielder reached its exact post-swap incoming kaari slot (zero teleport).
    const int new_bat_team = get_batting_team_index(&r->scoreboard);
    const int old_bat_team = (new_bat_team + 1) % 2;
    for (int r_idx = 0; r_idx < PLAYERS_IN_TEAM; r_idx++) {
        int old_reg = r->scoreboard.teams[old_bat_team].batter_order[r_idx];
        Vector3D new_post = m->players[PLAYERS_IN_TEAM + JOKER_COUNT + r_idx].body.location;
        ASSERT(
            vec3_distance_xz(&pre_swap_loc[old_reg], &new_post) < 0.35f,
            "departing regular arrived at its exact defensive post before swap"
        );

        int new_reg = r->scoreboard.teams[new_bat_team].batter_order[r_idx];
        Vector3D new_kaari = m->players[new_reg].body.location;
        ASSERT(
            vec3_distance_xz(&pre_swap_loc[PLAYERS_IN_TEAM + JOKER_COUNT + r_idx], &new_kaari) < 0.35f,
            "departing fielder arrived at its exact incoming kaari spot before swap"
        );
    }

    // Skip on the catching channel on tick 1.
    intent_push(&skipped->state->channels.catching, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(skipped, 1);
    ASSERT_EQ(
        END_INNING_STATE_NONE, (int)skipped->state->rules->referee.end_of_inning_state, "skipped side change done"
    );
    ASSERT_EQ(1, skipped->state->rules->scoreboard.inning, "skipped side change advanced inning");

    ASSERT(worlds_byte_identical(walked, skipped), "walked and skipped side changes reach byte-identical World");

    cleanup_scenario(walked);
    cleanup_scenario(skipped);
    return TEST_PASSED;
}

/**
 * CONTRACT: A walked Kotiutuskilpailu next-pair return and a skipped one reach the exact same
 * byte-identical World, preserve kaari home_locations, and step the waiting 3rd-base runner onto 3rd.
 */
int test_contest_pair_return_walked_and_skipped_reach_identical_world(void)
{
    ScenarioContext* walked = create_scenario();
    ScenarioContext* skipped = create_scenario();

    MatchSession* m = walked->state->match;
    GameRulesState* r = walked->state->rules;
    const FieldPositions* field = walked->state->field_positions;

    r->scoreboard.period = 4;
    r->scoreboard.mode = GAME_MODE_HOMERUN_CONTEST;
    r->scoreboard.pair_count = 3;
    const int bat = get_batting_team_index(&r->scoreboard);
    for (int p = 0; p < 3; p++) {
        r->scoreboard.teams[bat].batter_runner_indices[0][p] = p;
        r->scoreboard.teams[bat].batter_runner_indices[1][p] = p + 3;
    }
    r->homerun_contest.pair_index = 0;
    reset_for_new_half_inning(m, field, walked->state->match_rosters, r);
    initialize_referee_from_physical_state(walked);

    Vector3D kaari_before[PLAYERS_IN_TEAM + JOKER_COUNT];
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        kaari_before[i] = m->players[i].body.home_location;
    }

    // Simulate pair 0 ending (runner 3 out, batter 0 out on 3rd strike, ball at home).
    r->referee.batting_players[3].status = PLAYER_STATUS_OUT;
    r->referee.batting_players[3].current_safety_base = BASE_NONE;
    m->players[3].batting.presence.state = PLAYER_STATE_OUT;
    m->players[3].batting.presence.base_id = BASE_NONE;
    r->referee.homerun_pair_has_pitch = 1;
    r->between_pitch.has_ball_hit_ground = 1;
    m->ball.holder = m->fielding_posts.baseman[BASE_HOME];
    m->ball.location = field->pitcher;
    m->ball.previous_location = field->pitcher;
    m->ball.moving = 0;
    m->players[m->ball.holder].body.location = field->pitcher;
    m->players[0].body.location = (Vector3D){-12.0f, BALL_HEIGHT_WITH_PLAYER, -14.0f};
    m->players[3].body.location = (Vector3D){-20.0f, BALL_HEIGHT_WITH_PLAYER, -12.0f};
    simulate_frames(walked, 1);

    ASSERT_EQ(HR_PAIR_STATE_DETECTED, (int)r->referee.next_pair_state, "contest pair end detected");
    ASSERT_EQ(RETURN_CONTEST_PAIR, (int)m->return_play.kind, "contest pair enters RETURN_CONTEST_PAIR");
    ASSERT_EQ(1, r->homerun_contest.pair_index, "pair_index advanced to 1");

    clone_world(walked, skipped);

    for (int t = 0; t < 700 && r->referee.next_pair_state != HR_PAIR_STATE_NONE; t++) {
        simulate_frames(walked, 1);
    }
    ASSERT_EQ(HR_PAIR_STATE_NONE, (int)r->referee.next_pair_state, "walked contest pair return finishes cleanly");
    ASSERT_EQ(RETURN_NONE, (int)m->return_play.kind, "return_play cleared after contest pair");
    ASSERT_EQ(1, (int)walked->state->tick_facts.return_completed_smoothly, "walked contest pair is seamless");
    ASSERT_FLOAT_EQ(field->third_base_run.x, m->players[4].body.location.x, 1e-5f, "next runner stands on 3rd");
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        ASSERT_FLOAT_EQ(kaari_before[i].x, m->players[i].body.home_location.x, 1e-6f, "kaari x preserved on pair");
        ASSERT_FLOAT_EQ(kaari_before[i].z, m->players[i].body.home_location.z, 1e-6f, "kaari z preserved on pair");
    }

    intent_push(&skipped->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(skipped, 1);
    ASSERT_EQ(HR_PAIR_STATE_NONE, (int)skipped->state->rules->referee.next_pair_state, "skipped contest pair done");

    ASSERT(worlds_byte_identical(walked, skipped), "walked and skipped contest pairs reach byte-identical World");

    cleanup_scenario(walked);
    cleanup_scenario(skipped);
    return TEST_PASSED;
}

/**
 * CONTRACT: During live play INTENT_SKIP_RETURN is refused with RULE_SKIP_NEEDS_A_RETURN; during
 * an active return every play intent is refused with RULE_PLAY_STOPPED_FOR_RETURN, and repeating
 * INTENT_SKIP_RETURN across channels is repeat-safe.
 */
int test_return_gate_refuses_play_intents_and_skip_is_repeat_safe(void)
{
    // 1. Live play refuses INTENT_SKIP_RETURN.
    {
        ScenarioContext* ctx = create_scenario();
        intent_push(&ctx->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        simulate_frames(ctx, 1);
        int saw_skip_refusal = 0;
        for (int i = 0; i < ctx->state->tick_refusals.count; i++) {
            if (ctx->state->tick_refusals.items[i].rule == RULE_SKIP_NEEDS_A_RETURN) saw_skip_refusal = 1;
        }
        ASSERT_EQ(1, saw_skip_refusal, "skip during live play refused with RULE_SKIP_NEEDS_A_RETURN");
        cleanup_scenario(ctx);
    }

    // 2. Active return refuses play intents with RULE_PLAY_STOPPED_FOR_RETURN and accepts repeat-safe skip.
    {
        ScenarioContext* once = create_scenario();
        ScenarioContext* thrice = create_scenario();
        MatchSession* m = once->state->match;
        GameRulesState* r = once->state->rules;

        setup_batter_at_home(once, 0);
        initialize_referee_from_physical_state(once);
        snapshot_pitch_start_state(once);
        m->ball.holder = -1;
        m->ball.location = (Vector3D){0.0f, 0.0f, 10.0f};
        m->ball.on_ground = 1;
        m->ball.moving = 0;
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->events.ball_hit_ground = 1;
        simulate_frames(once, 1);
        ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "setup: active foul return");

        // Push play intents on both channels -> every one must be refused with RULE_PLAY_STOPPED_FOR_RETURN.
        intent_push(
            &once->state->channels.batting,
            (IntentMessage){.kind = INTENT_BASE_RUN, .as.base_run = {.base = BASE_HOME, .command = RUN_COMMIT}}
        );
        intent_push(
            &once->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.5f}}
        );
        intent_push(
            &once->state->channels.catching,
            (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {BASE_FIRST}}
        );
        simulate_frames(once, 1);

        int saw_batting_refusal = 0, saw_catching_refusal = 0;
        for (int i = 0; i < once->state->tick_refusals.count; i++) {
            if (once->state->tick_refusals.items[i].rule == RULE_PLAY_STOPPED_FOR_RETURN) {
                if (once->state->tick_refusals.items[i].side == REFUSAL_SIDE_BATTING) saw_batting_refusal = 1;
                if (once->state->tick_refusals.items[i].side == REFUSAL_SIDE_CATCHING) saw_catching_refusal = 1;
            }
        }
        ASSERT_EQ(1, saw_batting_refusal, "batting play intent refused during return");
        ASSERT_EQ(1, saw_catching_refusal, "catching play intent refused during return");
        ASSERT_EQ(CATCHING_ACTION_NONE, (int)m->catching_action.kind, "refused pitch/throw began nothing");
        ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "refused intents leave return active");

        // Repeat-safety: skipping once vs. skipping 3x across both channels yields byte-identical World.
        clone_world(once, thrice);
        intent_push(&once->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        simulate_frames(once, 1);

        intent_push(&thrice->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        intent_push(&thrice->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        intent_push(&thrice->state->channels.catching, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        simulate_frames(thrice, 1);

        ASSERT(worlds_byte_identical(once, thrice), "INTENT_SKIP_RETURN is repeat-safe across channels");
        cleanup_scenario(once);
        cleanup_scenario(thrice);
    }

    return TEST_PASSED;
}

/**
 * CONTRACT: Human Action 1 (KEY_2 release) during an active return emits INTENT_SKIP_RETURN
 * through action_invocations and completes the return on that tick.
 */
int test_human_action1_skips_active_return(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    r->scoreboard.teams[0].control = CONTROL_PLAYER_1;
    r->scoreboard.teams[1].control = CONTROL_AI;

    setup_batter_at_home(ctx, 0);
    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    m->ball.holder = -1;
    m->ball.location = (Vector3D){0.0f, 0.0f, 10.0f};
    m->ball.on_ground = 1;
    m->ball.moving = 0;
    r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
    m->events.ball_hit_ground = 1;
    simulate_frames(ctx, 1);

    ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "setup: foul return active");

    // Release Action 1 (KEY_2) on P1 -> action_invocations emits INTENT_SKIP_RETURN -> return finishes.
    ctx->state->key_states->released[CONTROL_PLAYER_1][KEY_2] = 1;
    action_invocations(
        m, &ctx->state->field_positions->arena, ctx->state->client_input, ctx->state->key_states, &r->scoreboard,
        &r->referee, &r->half_inning, &ctx->state->channels
    );
    simulate_frames(ctx, 1);
    ctx->state->key_states->released[CONTROL_PLAYER_1][KEY_2] = 0;

    ASSERT_EQ(FOUL_STATE_NONE, (int)r->referee.foul_state, "Action 1 skipped the foul return");
    ASSERT_EQ(RETURN_NONE, (int)m->return_play.kind, "return_play cleared after human skip");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

static int assert_all_return_targets_disjoint(const ScenarioContext* ctx, const char* label)
{
    const ReturnPlayState* rp = &ctx->state->match->return_play;
    const FieldPositions* field = ctx->state->field_positions;
    const int total = 2 * PLAYERS_IN_TEAM + JOKER_COUNT;
    const int batting_end = PLAYERS_IN_TEAM + JOKER_COUNT;

    ASSERT(rp->kind != RETURN_NONE, label);
    for (int i = 0; i < total; i++) {
        const Vector3D p = rp->target_location[i];
        ASSERT(arena_point_inside(&field->arena, p.x, p.z, FENCE_OFFSET), label);
        for (int j = i + 1; j < total; j++) {
            const float d = vec3_distance_xz(&p, &rp->target_location[j]);
            const int same_team = ((i < batting_end) == (j < batting_end));
            const float min_sep = same_team ? 1.35f : 0.45f;
            ASSERT(d >= min_sep, label);
        }
    }
    return TEST_PASSED;
}

/**
 * CONTRACT: Across every dead-ball return kind (loaded-base foul, contest pair, normal & contest
 * side-change crossing, and period-break bench exit), all 21 players receive mutually disjoint
 * target slots strictly inside ArenaGeometry (same-team >= 1.35 u, cross-team >= 0.45 u).
 */
int test_return_targets_are_mutually_disjoint(void)
{
    // 1. Loaded-base foul return.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        setup_batter_at_home(ctx, 0);
        place_runner_at_base(ctx, 1, BASE_FIRST, 0.0f);
        place_runner_at_base(ctx, 2, BASE_SECOND, 0.0f);
        place_runner_at_base(ctx, 3, BASE_THIRD, 0.0f);
        initialize_referee_from_physical_state(ctx);
        snapshot_pitch_start_state(ctx);
        r->referee.foul_state = FOUL_STATE_DETECTED;
        return_play_begin_if_needed(m, ctx->state->field_positions, r);
        ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "loaded-base foul planned");
        if (assert_all_return_targets_disjoint(ctx, "foul return targets must be disjoint and inside arena") !=
            TEST_PASSED) {
            cleanup_scenario(ctx);
            return TEST_FAILED;
        }
        cleanup_scenario(ctx);
    }

    // 2. Normal side-change crossing (regulars -> posts, jokers -> bench, fielders -> incoming kaari).
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->scoreboard.period = 0;
        r->scoreboard.inning = 0;
        r->scoreboard.half_innings_in_period = 4;
        r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
        return_play_begin_if_needed(m, ctx->state->field_positions, r);
        ASSERT_EQ(RETURN_SIDE_CHANGE, (int)m->return_play.kind, "normal side change planned");
        if (assert_all_return_targets_disjoint(ctx, "normal side-change targets must be disjoint and inside arena") !=
            TEST_PASSED) {
            cleanup_scenario(ctx);
            return TEST_FAILED;
        }
        cleanup_scenario(ctx);
    }

    // 3. Contest pair change & contest side-change crossing (5 pairs, 3rd-base queue, Pair 0 batter at plate).
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->scoreboard.period = 4;
        r->scoreboard.inning = 0;
        r->scoreboard.pair_count = 5;
        for (int t = 0; t < 2; t++) {
            for (int k = 0; k < 5; k++) {
                r->scoreboard.teams[t].batter_runner_indices[0][k] = k;
                r->scoreboard.teams[t].batter_runner_indices[1][k] = k + 5;
            }
        }
        r->homerun_contest.pair_index = 1;
        r->referee.next_pair_state = HR_PAIR_STATE_DETECTED;
        return_play_begin_if_needed(m, ctx->state->field_positions, r);
        ASSERT_EQ(RETURN_CONTEST_PAIR, (int)m->return_play.kind, "contest pair return planned");
        if (assert_all_return_targets_disjoint(ctx, "contest pair targets must be disjoint and inside arena") !=
            TEST_PASSED) {
            cleanup_scenario(ctx);
            return TEST_FAILED;
        }

        // Now plan a contest side-change crossing (inning 0 -> inning 1).
        m->return_play = (ReturnPlayState){0};
        r->referee.next_pair_state = HR_PAIR_STATE_NONE;
        r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
        return_play_begin_if_needed(m, ctx->state->field_positions, r);
        ASSERT_EQ(RETURN_SIDE_CHANGE, (int)m->return_play.kind, "contest side change planned");
        if (assert_all_return_targets_disjoint(ctx, "contest side-change targets must be disjoint and inside arena") !=
            TEST_PASSED) {
            cleanup_scenario(ctx);
            return TEST_FAILED;
        }
        cleanup_scenario(ctx);
    }

    // 4. Period-break exit (both full teams to their respective 2-row bench grids).
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->scoreboard.period = 0;
        r->scoreboard.inning = 3; // last half-inning of period 0 -> PERIOD_TRANSITION_INTER_PERIOD
        r->scoreboard.half_innings_in_period = 4;
        r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
        return_play_begin_if_needed(m, ctx->state->field_positions, r);
        ASSERT_EQ(RETURN_BREAK_EXIT, (int)m->return_play.kind, "period break exit planned");
        if (assert_all_return_targets_disjoint(ctx, "break-exit bench targets must be disjoint and inside arena") !=
            TEST_PASSED) {
            cleanup_scenario(ctx);
            return TEST_FAILED;
        }
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}
