#include "all_contracts.h"
#include "action_invocations.h"
#include "ball_flight.h"
#include "camera_view.h"
#include "engine_tick.h"
#include "field_layout.h"
#include "game_reset.h"
#include "intent_channel.h"
#include "player_view.h"
#include "return_play.h"
#include "rules_pure/player_utils.h"
#include "rules_state.h"
#include "scenario_builder.h"
#include "stadium_layout.h"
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
    m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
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
    ASSERT(!player_holds_bat(m, 0), "the batter left his bat when he set off");

    // Fork identical worlds at the start of the return.
    clone_world(walked, skipped);

    // Path A: walk the return to completion, checking monotonic progress (no ping-pong) during walking.
    int walk_ticks = 0;
    int saw_walking = 0;
    int saw_batter_ready = 0;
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
            if (m->return_play.arrived[0]) {
                ASSERT(player_holds_bat(m, 0), "the batter takes his bat as soon as he reaches the ready spot");
                saw_batter_ready = 1;
            }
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
    ASSERT_EQ(1, saw_batter_ready, "observed the batter ready before the return finished");
    ASSERT(player_holds_bat(m, 0), "the batter still has the bat when play resumes");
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

    // Walk to completion; capture arriving positions of all 24 persistent players right before the swap commits.
    Vector3D pre_swap_loc[TOTAL_PLAYERS];
    int captured_pre_swap = 0;
    for (int t = 0; t < 1800 && r->referee.end_of_inning_state != END_INNING_STATE_NONE; t++) {
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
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

    // Verify seamless 24-body continuity: every single player 0..23 (9 new fielders, 3 new bench jokers,
    // 9 incoming regulars, and 3 incoming bench jokers walking onto kaari wings) arrived at their OWN exact
    // post-swap coordinate before reset_for_new_half_inning ran (zero cross-index pop or teleport).
    ASSERT_EQ(get_batting_team_index(&r->scoreboard), m->batting_team, "batting_team flipped in place");
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        ASSERT(
            vec3_distance_xz(&pre_swap_loc[i], &m->players[i].body.location) < 0.35f,
            "every persistent player 0..23 arrived at its exact own post-swap coordinate"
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

    // The designated runner is already out. The former batter is now put out at second.
    r->referee.batting_players[3].status = PLAYER_STATUS_OUT;
    r->referee.batting_players[3].current_safety_base = BASE_NONE;
    m->players[3].batting.presence.state = PLAYER_STATE_OUT;
    m->players[3].batting.presence.base_id = BASE_NONE;
    r->referee.batting_players[3].base_at_pitch_start = BASE_THIRD;
    r->referee.batting_players[0].base_at_pitch_start = BASE_HOME;
    place_runner_at_base(walked, 0, BASE_FIRST, 0.5f);
    r->referee.batting_players[0].current_safety_base = BASE_FIRST;
    m->players[0].body.home_location = kaari_before[0];
    r->referee.homerun_pair_has_pitch = 1;
    r->between_pitch.has_ball_hit_ground = 1;
    m->ball.holder = m->fielding_posts.baseman[BASE_SECOND];
    m->ball.location = field->second_base;
    m->ball.previous_location = field->second_base;
    m->ball.moving = 0;
    m->players[m->ball.holder].body.location = field->second_base;
    m->players[3].body.location = (Vector3D){-20.0f, BALL_HEIGHT_WITH_PLAYER, -12.0f};
    simulate_frames(walked, 1);

    ASSERT_EQ(PLAYER_STATUS_OUT, (int)r->referee.batting_players[0].status, "former batter is out at second");
    ASSERT_EQ(HR_PAIR_STATE_DETECTED, (int)r->referee.next_pair_state, "pair ends without a throw home");
    ASSERT_EQ(EVENT_NEXT_PAIR, (int)walked->state->announcement, "next pair is announced on the out");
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
            (IntentMessage){.kind = INTENT_RUNNER_ORDER,
                            .as.runner_order = {.base = BASE_HOME, .order = RUNNER_ORDER_NOW}}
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

    // The end of a press that began before the walk skips nothing: it belongs to the play that ended.
    KeyStates* keys = ctx->state->key_states;
    keys->released[CONTROL_PLAYER_1][KEY_2] = 1;
    action_invocations(
        m, ctx->state->field_positions, ctx->state->client_input, keys, &r->scoreboard, &r->referee, &r->half_inning,
        &ctx->state->channels
    );
    simulate_frames(ctx, 1);
    ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "a press from before the walk does not skip it");

    // A whole tap of Action 1 (KEY_2) on P1 -> action_invocations emits INTENT_SKIP_RETURN -> return finishes.
    keys->pressed[CONTROL_PLAYER_1][KEY_2] = 1;
    keys->released[CONTROL_PLAYER_1][KEY_2] = 1;
    action_invocations(
        m, ctx->state->field_positions, ctx->state->client_input, ctx->state->key_states, &r->scoreboard, &r->referee,
        &r->half_inning, &ctx->state->channels
    );
    simulate_frames(ctx, 1);
    keys->pressed[CONTROL_PLAYER_1][KEY_2] = 0;
    keys->released[CONTROL_PLAYER_1][KEY_2] = 0;

    ASSERT_EQ(FOUL_STATE_NONE, (int)r->referee.foul_state, "Action 1 skipped the foul return");
    ASSERT_EQ(RETURN_NONE, (int)m->return_play.kind, "return_play cleared after human skip");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

static int assert_all_return_targets_disjoint(const ScenarioContext* ctx, const char* label)
{
    const ReturnPlayState* rp = &ctx->state->match->return_play;
    const FieldPositions* field = ctx->state->field_positions;

    ASSERT(rp->kind != RETURN_NONE, label);
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        const Vector3D p = rp->target_location[i];
        ASSERT(arena_point_inside(&field->arena, p.x, p.z, FENCE_OFFSET), label);
        for (int j = i + 1; j < TOTAL_PLAYERS; j++) {
            const float d = vec3_distance_xz(&p, &rp->target_location[j]);
            const int same_team = (player_team(i) == player_team(j));
            const float min_sep = same_team ? 1.35f : 0.45f;
            ASSERT(d >= min_sep, label);
            // Whoever passes by the dugout on the way stops at a spot of his own there too.
            if (rp->bench_stage[i] == RETURN_BENCH_PENDING && rp->bench_stage[j] == RETURN_BENCH_PENDING) {
                ASSERT(vec3_distance_xz(&rp->bench_location[i], &rp->bench_location[j]) >= 1.35f, label);
            }
        }
    }
    return TEST_PASSED;
}

/**
 * CONTRACT: Each of the 24 players owns one spot in his own team's dugout, every route there uses it,
 * and the spots of a team stand apart (>= 1.35 u) inside its shelter.
 */
int test_every_player_owns_one_dugout_spot_inside_his_shelter(void)
{
    ScenarioContext* ctx = create_scenario();
    const FieldPositions* fp = ctx->state->field_positions;
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        const Vector3D spot = reset_dugout_spot(fp, i);
        const Vector3D bench = (player_team(i) == 0) ? fp->home_bench : fp->away_bench;
        ASSERT(
            fabsf(spot.x - bench.x) <= STADIUM_DUGOUT_HALF_W - 0.5f, "dugout spot stands inside the shelter's width"
        );
        ASSERT(
            spot.z >= STADIUM_DUGOUT_FRONT_Z + 0.5f && spot.z <= STADIUM_DUGOUT_BACK_Z - 0.5f,
            "dugout spot stands under the shelter's roof"
        );
        for (int j = i + 1; j < TOTAL_PLAYERS; j++) {
            if (player_team(i) != player_team(j)) continue;
            const Vector3D other = reset_dugout_spot(fp, j);
            ASSERT(vec3_distance_xz(&spot, &other) >= 1.35f, "teammates' dugout spots stand apart");
        }
    }
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

/**
 * CONTRACT: Across every dead-ball return kind (loaded-base foul, contest pair, normal & contest
 * side-change crossing, and period-break bench exit), all 24 players receive mutually disjoint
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

    // 5. Match end (the winners' voittorinki round home plate, the others to their dugout spots).
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        r->scoreboard.period = 1;
        r->scoreboard.half_innings_in_period = 4;
        r->scoreboard.inning = 7; // the last half-inning of the second period
        test_record_completed_score(&r->record, 0, 2, 1);
        scenario_set_phase_score(ctx, 3, 1);
        r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
        return_play_begin_if_needed(m, ctx->state->field_positions, r);
        ASSERT_EQ(RETURN_MATCH_END, (int)m->return_play.kind, "match end planned");
        if (assert_all_return_targets_disjoint(ctx, "match-end targets must be disjoint and inside arena") !=
            TEST_PASSED) {
            cleanup_scenario(ctx);
            return TEST_FAILED;
        }
        cleanup_scenario(ctx);
    }

    // 4. Period-break exit (both full teams to their own dugout spots).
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

/**
 * CONTRACT: All 24 players persist across side changes with their own permanent PlayerId and
 * roster attributes. During defense, the catching team's 3 jokers rest on their dugout bench
 * (post == FIELDING_POST_BENCH) and walk directly onto the kaari outer wings on side change, while
 * the departing batting team's 3 jokers walk onto their own bench.
 */
int test_bench_jokers_rest_on_bench_and_walk_to_kaari_wings_on_side_change(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* fp = ctx->state->field_positions;

    // Give every player on both teams distinct roster attributes so identity persistence is observable.
    for (int club = 0; club < 2; club++) {
        for (int s = 0; s < ROSTER_SIZE; s++) {
            ctx->state->match_rosters[club].players[s].speed = 1 + (s + club) % 5;
            ctx->state->match_rosters[club].players[s].power = 1 + (s * 2 + club) % 5;
        }
    }
    r->scoreboard.teams[0].value = 1;
    r->scoreboard.teams[1].value = 2;
    r->scoreboard.period = 0;
    r->scoreboard.inning = 0;
    r->scoreboard.half_innings_in_period = 4;

    reset_for_new_half_inning(m, fp, ctx->state->match_rosters, r);
    ASSERT_EQ(0, m->batting_team, "Team 0 starts batting");

    // Verify all 3 Team 1 jokers (21..23) rest on away_bench with post == FIELDING_POST_BENCH
    // and carry Team 1's actual roster attributes.
    for (int j = 0; j < JOKER_COUNT; j++) {
        const int pid = team_player_id(1, PLAYERS_IN_TEAM + j);
        const Vector3D expected_bench = reset_dugout_spot(fp, pid);
        ASSERT_EQ(1, player_is_bench_joker(m, pid), "catching team joker is marked as bench joker");
        ASSERT_EQ(0, player_is_fielding(m, pid), "bench joker is not an active fielder");
        ASSERT_FLOAT_EQ(expected_bench.x, m->players[pid].body.location.x, 1e-4f, "bench joker rests at away_bench x");
        ASSERT_FLOAT_EQ(expected_bench.z, m->players[pid].body.location.z, 1e-4f, "bench joker rests at away_bench z");
        ASSERT_EQ(
            ctx->state->match_rosters[1].players[PLAYERS_IN_TEAM + j].speed, m->players[pid].attributes.speed,
            "bench joker carries own roster speed before batting"
        );
    }

    // Trigger side change (Team 0 -> Team 1 batting) and walk the return to completion.
    r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
    return_play_begin_if_needed(m, fp, r);
    ASSERT_EQ(RETURN_SIDE_CHANGE, (int)m->return_play.kind, "side-change return started");

    // Verify Team 1's bench jokers are routed from away_bench to kaari wings, and Team 0's jokers to home_bench.
    for (int j = 0; j < JOKER_COUNT; j++) {
        const int incoming_joker = team_player_id(1, PLAYERS_IN_TEAM + j);
        const Vector3D kaari_wing = m->return_play.target_location[incoming_joker];
        const float dx = kaari_wing.x - fp->pitch_plate.x;
        const float dz = kaari_wing.z - fp->pitch_plate.z;
        const float radius = sqrtf(dx * dx + dz * dz);
        ASSERT(radius >= HOME_RADIUS - 0.5f && radius <= HOME_RADIUS * 1.4f, "bench joker walks onto kaari wing");

        const int outgoing_joker = team_player_id(0, PLAYERS_IN_TEAM + j);
        const Vector3D home_spot = reset_dugout_spot(fp, outgoing_joker);
        ASSERT_FLOAT_EQ(
            home_spot.x, m->return_play.target_location[outgoing_joker].x, 1e-4f,
            "outgoing Team 0 joker walks to home_bench x"
        );
        ASSERT_FLOAT_EQ(
            home_spot.z, m->return_play.target_location[outgoing_joker].z, 1e-4f,
            "outgoing Team 0 joker walks to home_bench z"
        );
    }

    int finished = 0;
    for (int t = 0; t < 1800; t++) {
        return_play_step(m, fp);
        if (m->return_play.finished) {
            finished = 1;
            break;
        }
    }
    ASSERT_EQ(1, finished, "24-player side-change return completes cleanly");

    // Advance scoreboard to Team 1 batting and complete the half-inning reset.
    r->scoreboard.inning = 1;
    reset_for_new_half_inning(m, fp, ctx->state->match_rosters, r);
    ASSERT_EQ(1, m->batting_team, "Team 1 now bats");

    // All 24 players kept their exact permanent PlayerId and roster attributes across the swap.
    for (int team = 0; team < 2; team++) {
        for (int s = 0; s < ROSTER_SIZE; s++) {
            const int pid = team_player_id(team, s);
            ASSERT_EQ(
                ctx->state->match_rosters[team].players[s].speed, m->players[pid].attributes.speed,
                "permanent PlayerId retains roster speed across side change"
            );
            ASSERT_EQ(
                ctx->state->match_rosters[team].players[s].power, m->players[pid].attributes.power,
                "permanent PlayerId retains roster power across side change"
            );
        }
    }
    for (int j = 0; j < JOKER_COUNT; j++) {
        const int t0_joker = team_player_id(0, PLAYERS_IN_TEAM + j);
        const int t1_joker = team_player_id(1, PLAYERS_IN_TEAM + j);
        ASSERT_EQ(1, player_is_bench_joker(m, t0_joker), "Team 0 jokers now rest on home_bench");
        ASSERT_EQ(1, player_is_batting(m, t1_joker), "Team 1 jokers are now active batting jokers");
        ASSERT_EQ(JOKER_AVAILABLE, (int)m->players[t1_joker].batting.joker, "Team 1 jokers are available to bat");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

static float planar_angle_delta_deg(Vector3D a, Vector3D b)
{
    const float la = sqrtf(a.x * a.x + a.z * a.z);
    const float lb = sqrtf(b.x * b.x + b.z * b.z);
    if (la < 1e-5f || lb < 1e-5f) return 0.0f;
    float c = (a.x * b.x + a.z * b.z) / (la * lb);
    if (c > 1.0f) c = 1.0f;
    if (c < -1.0f) c = -1.0f;
    return acosf(c) * 180.0f / (float)PI;
}

/**
 * CONTRACT: Bench-as-equipment-exchange on RETURN_SIDE_CHANGE routes all 9 departing fielders
 * and 9 departing batting regulars via their own team dugout, swaps gloves (and drops any held
 * ball) right at the dugout, and converges all 24 players' position, orientation, glove state,
 * and PlayerView animation model BEFORE reset_for_new_half_inning commits (zero visual pop).
 */
int test_side_change_bench_exchange_converges_equipment_and_pose_with_zero_pop(void)
{
    ScenarioContext* walked = create_scenario();
    ScenarioContext* skipped = create_scenario();

    MatchSession* m = walked->state->match;
    GameRulesState* r = walked->state->rules;
    const FieldPositions* fp = walked->state->field_positions;

    reset_for_new_half_inning(m, fp, walked->state->match_rosters, r);
    initialize_referee_from_physical_state(walked);

    PlayerView view;
    player_view_init(&view, m);

    // Pitcher (Team 1, id 12) holds the ball at home; scatter a runner and an outfielder; trigger 3rd out.
    const int pitcher_id = m->fielding_posts.baseman[BASE_HOME];
    m->ball.holder = pitcher_id;
    m->ball.visible = 0;
    m->ball.moving = 0;
    m->ball.location = fp->pitcher;
    m->ball.previous_location = fp->pitcher;
    m->players[1].body.location = fp->first_base_run;
    m->players[14].body.location = (Vector3D){14.0f, BALL_HEIGHT_WITH_PLAYER, -34.0f};
    r->half_inning.outs = 3;
    simulate_frames(walked, 1);
    player_view_after_tick(&view, &walked->state->tick_facts);

    ASSERT_EQ(RETURN_SIDE_CHANGE, (int)m->return_play.kind, "entered RETURN_SIDE_CHANGE");
    ASSERT_EQ(RETURN_BENCH_PENDING, (int)m->return_play.bench_stage[0], "outgoing batting regular routes via bench");
    ASSERT_EQ(RETURN_BENCH_NONE, (int)m->return_play.bench_stage[9], "outgoing batting joker heads directly to bench");
    ASSERT_EQ(RETURN_BENCH_PENDING, (int)m->return_play.bench_stage[pitcher_id], "outgoing fielder routes via bench");
    ASSERT_EQ(RETURN_BENCH_NONE, (int)m->return_play.bench_stage[21], "bench joker walks directly to kaari wing");

    clone_world(walked, skipped);

    int saw_batter_put_on_glove_at_bench = 0;
    int saw_fielder_drop_glove_and_ball_at_bench = 0;
    Vector3D pre_loc[TOTAL_PLAYERS];
    Vector3D pre_orient[TOTAL_PLAYERS];
    int pre_glove[TOTAL_PLAYERS];
    PlayerAnimationModel pre_model[TOTAL_PLAYERS];

    for (int t = 0; t < 1800 && r->referee.end_of_inning_state != END_INNING_STATE_NONE; t++) {
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            pre_loc[i] = m->players[i].body.location;
            pre_orient[i] = m->players[i].body.orientation;
            pre_glove[i] = player_wears_glove(m, i);
            pre_model[i] = view.players[i].model;
        }
        simulate_frames(walked, 1);
        player_view_after_tick(&view, &walked->state->tick_facts);

        if (m->return_play.kind == RETURN_SIDE_CHANGE) {
            if (m->return_play.bench_stage[0] == RETURN_BENCH_DONE) {
                ASSERT(!player_holds_bat(m, 0), "outgoing batter drops bat at dugout before jogging to field");
                if (player_wears_glove(m, 0) == 1 && (view.players[0].model == PLAYER_ANIM_WALK_NO_BALL ||
                                                      view.players[0].model == PLAYER_ANIM_RUN_NO_BALL)) {
                    saw_batter_put_on_glove_at_bench = 1;
                }
            }
            if (m->return_play.bench_stage[pitcher_id] == RETURN_BENCH_DONE && player_wears_glove(m, pitcher_id) == 0 &&
                m->ball.holder == -1 &&
                (view.players[pitcher_id].model == PLAYER_ANIM_WALK_BARE ||
                 view.players[pitcher_id].model == PLAYER_ANIM_RUN_BARE)) {
                saw_fielder_drop_glove_and_ball_at_bench = 1;
            }
        }
    }

    ASSERT_EQ(END_INNING_STATE_NONE, (int)r->referee.end_of_inning_state, "side change completed naturally");
    ASSERT_EQ(1, saw_batter_put_on_glove_at_bench, "outgoing batter visibly put on glove at home dugout");
    ASSERT_EQ(1, saw_fielder_drop_glove_and_ball_at_bench, "outgoing pitcher dropped glove & ball at away dugout");
    ASSERT_EQ(PLAYER_ANIM_THROW_RELEASE, view.pallopoika.model, "pallopoika tossed fresh ball on reset tick");

    // Zero-pop convergence check across all 24 persistent players across the reset boundary.
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        ASSERT(
            vec3_distance_xz(&pre_loc[i], &m->players[i].body.location) < 0.01f,
            "every player 0..23 converged to exact post-reset (x, z) before reset ran"
        );
        ASSERT(
            planar_angle_delta_deg(pre_orient[i], m->players[i].body.orientation) < 0.5f,
            "every player 0..23 converged to exact post-reset orientation before reset ran"
        );
        ASSERT_EQ(
            pre_glove[i], player_wears_glove(m, i),
            "every player 0..23 already wore its exact post-reset glove state before reset ran"
        );
        ASSERT_EQ(
            (int)pre_model[i], (int)view.players[i].model,
            "every player 0..23 already held its exact post-reset idle animation mesh (zero visual pop)"
        );
    }

    intent_push(&skipped->state->channels.catching, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(skipped, 1);
    ASSERT(worlds_byte_identical(walked, skipped), "walked bench-exchange and skipped side change are byte-identical");

    cleanup_scenario(walked);
    cleanup_scenario(skipped);
    return TEST_PASSED;
}

/**
 * CONTRACT: When an unbounced foul fly ball sails over the outfield boards toward the scenic lake,
 * return_play holds dead_ball_settled == 0 (so camera_subject keeps following the ball) all the way
 * through flight and the lake splash plus a brief linger beat — while bodies already start walking
 * back in parallel — then glides the camera smoothly back to home before reset_for_foul_play commits,
 * and skipping still reaches the byte-identical World.
 */
int test_foul_return_watches_lake_ball_then_glides_camera_home(void)
{
    ScenarioContext* walked = create_scenario();
    ScenarioContext* skipped = create_scenario();

    MatchSession* m = walked->state->match;
    GameRulesState* r = walked->state->rules;
    const FieldPositions* fp = walked->state->field_positions;

    reset_for_new_half_inning(m, fp, walked->state->match_rosters, r);
    setup_batter_at_home(walked, 0);
    initialize_referee_from_physical_state(walked);
    snapshot_pitch_start_state(walked);

    // Launch a towering batted fly ball aimed directly over the right-center fence into the lake (x~45, z~-155).
    m->ball.location = (Vector3D){0.0f, 1.5f, 0.0f};
    m->ball.previous_location = m->ball.location;
    launch_batted_ball(&m->ball, (Vector3D){0.32f, 0.45f, -1.10f}, 10);
    m->events.ball_hit_by_bat = 1;

    CameraView cam;
    camera_view_snap(&cam, camera_subject(m));

    int saw_left_arena = 0;
    for (int t = 0; t < 200; t++) {
        simulate_frames(walked, 1);
        camera_view_after_tick(&cam, camera_subject(m), &walked->state->tick_facts);
        if (m->return_play.kind == RETURN_FOUL) {
            saw_left_arena = m->ball.left_arena;
            break;
        }
    }
    ASSERT_EQ(1, saw_left_arena, "high right-center blast cleared the outfield boards");
    ASSERT_EQ(RETURN_FOUL, (int)m->return_play.kind, "over-the-fence blast triggered RETURN_FOUL");

    clone_world(walked, skipped);

    int saw_walking_while_ball_in_flight = 0;
    int saw_lake_splash_while_watching = 0;
    int post_splash_watch_ticks = 0;
    int saw_ball_settled = 0;
    int min_settled_observed = 0;

    for (int t = 0; t < 800 && r->referee.foul_state != FOUL_STATE_NONE; t++) {
        simulate_frames(walked, 1);
        CameraSubject subj = camera_subject(m);
        camera_view_after_tick(&cam, subj, &walked->state->tick_facts);

        if (m->return_play.kind == RETURN_FOUL) {
            if (m->ball.left_arena && m->ball.moving) {
                ASSERT_EQ(
                    0, m->return_play.dead_ball_settled,
                    "dead_ball_settled stays 0 while lake-bound foul ball is still moving"
                );
                ASSERT(subj.location.z < -80.0f, "camera_subject stays on the deep foul ball rather than home");
                if (m->return_play.walking) {
                    saw_walking_while_ball_in_flight = 1;
                }
            }
            if (walked->state->tick_facts.ball_splashed_lake) {
                ASSERT_EQ(0, m->return_play.dead_ball_settled, "lake splash happens before dead_ball_settled");
                saw_lake_splash_while_watching = 1;
            } else if (saw_lake_splash_while_watching && !m->return_play.dead_ball_settled) {
                post_splash_watch_ticks++;
            }
            if (m->return_play.dead_ball_settled) {
                saw_ball_settled = 1;
                if (m->return_play.min_settled_ticks > min_settled_observed) {
                    min_settled_observed = m->return_play.min_settled_ticks;
                }
            }
        }
    }

    ASSERT_EQ(FOUL_STATE_NONE, (int)r->referee.foul_state, "lake foul return completed cleanly");
    ASSERT_EQ(
        1, saw_walking_while_ball_in_flight,
        "players start walking back in parallel while camera watches the lake-bound foul ball"
    );
    ASSERT_EQ(1, saw_lake_splash_while_watching, "camera watched the ball splash into the lake");
    ASSERT(post_splash_watch_ticks >= 25, "camera lingered briefly on the lake splash before gliding home");
    ASSERT_EQ(1, saw_ball_settled, "dead_ball_settled engaged after splash linger");
    ASSERT(min_settled_observed >= 50, "camera glide window reserved so camera settles smoothly back at home");
    ASSERT_EQ(1, (int)walked->state->tick_facts.return_completed_smoothly, "lake foul reset seamlessly without a cut");
    ASSERT(fabsf(cam.focus.z) < 8.0f, "camera settled smoothly back near home before fresh toss");

    intent_push(&skipped->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
    simulate_frames(skipped, 1);
    ASSERT(worlds_byte_identical(walked, skipped), "watched lake foul and skipped lake foul reach identical World");

    cleanup_scenario(walked);
    cleanup_scenario(skipped);
    return TEST_PASSED;
}

/**
 * CONTRACT: (A) On RETURN_CONTEST_PAIR the incoming batter arrives in PLAYER_ANIM_BATTER_READY with
 * exact post-reset orientation before reset_for_next_pair runs (zero walk flicker); (B) on
 * RETURN_BREAK_EXIT fielders reaching their dugout drop both gloves and any carried ball.
 */
int test_contest_pair_and_break_exit_converge_poses_and_drop_equipment(void)
{
    // Part A: Kotiutuskilpailu next-pair batter pose & orientation convergence.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* fp = ctx->state->field_positions;

        r->scoreboard.period = 4;
        r->scoreboard.mode = GAME_MODE_HOMERUN_CONTEST;
        r->scoreboard.pair_count = 3;
        const int bat = get_batting_team_index(&r->scoreboard);
        for (int p = 0; p < 3; p++) {
            r->scoreboard.teams[bat].batter_runner_indices[0][p] = p;
            r->scoreboard.teams[bat].batter_runner_indices[1][p] = p + 3;
        }
        r->homerun_contest.pair_index = 0;
        reset_for_new_half_inning(m, fp, ctx->state->match_rosters, r);
        initialize_referee_from_physical_state(ctx);

        PlayerView view;
        player_view_init(&view, m);

        r->referee.batting_players[3].status = PLAYER_STATUS_OUT;
        r->referee.batting_players[3].current_safety_base = BASE_NONE;
        m->players[3].batting.presence.state = PLAYER_STATE_OUT;
        m->players[3].batting.presence.base_id = BASE_NONE;
        r->referee.homerun_pair_has_pitch = 1;
        r->between_pitch.has_ball_hit_ground = 1;
        m->ball.holder = m->fielding_posts.baseman[BASE_HOME];
        m->ball.location = fp->pitcher;
        m->ball.previous_location = fp->pitcher;
        m->ball.moving = 0;
        m->players[m->ball.holder].body.location = fp->pitcher;
        simulate_frames(ctx, 1);
        player_view_after_tick(&view, &ctx->state->tick_facts);
        ASSERT_EQ(RETURN_CONTEST_PAIR, (int)m->return_play.kind, "entered RETURN_CONTEST_PAIR");

        const int next_batter = team_player_id(bat, 1);
        Vector3D pre_orient = {0};
        PlayerAnimationModel pre_model = PLAYER_ANIM_STAND_BARE;
        for (int t = 0; t < 700 && r->referee.next_pair_state != HR_PAIR_STATE_NONE; t++) {
            pre_orient = m->players[next_batter].body.orientation;
            pre_model = view.players[next_batter].model;
            simulate_frames(ctx, 1);
            player_view_after_tick(&view, &ctx->state->tick_facts);
        }

        ASSERT_EQ(HR_PAIR_STATE_NONE, (int)r->referee.next_pair_state, "contest pair return finished");
        ASSERT_EQ(
            PLAYER_ANIM_BATTER_READY, (int)pre_model, "incoming contest batter already in BATTER_READY pre-reset"
        );
        ASSERT_EQ(
            PLAYER_ANIM_BATTER_READY, (int)view.players[next_batter].model,
            "incoming contest batter stays in BATTER_READY post-reset (zero walk flicker)"
        );
        ASSERT(
            planar_angle_delta_deg(pre_orient, m->players[next_batter].body.orientation) < 0.5f,
            "incoming contest batter orientation matches post-reset verbatim"
        );
        cleanup_scenario(ctx);
    }

    // Part B: Period-break bench exit drops gloves & carried ball upon dugout arrival.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* fp = ctx->state->field_positions;

        r->scoreboard.period = 0;
        r->scoreboard.inning = 3;
        r->scoreboard.half_innings_in_period = 4;
        reset_for_new_half_inning(m, fp, ctx->state->match_rosters, r);
        initialize_referee_from_physical_state(ctx);

        const int catch_team = (m->batting_team + 1) % 2;
        const int pitcher_id = m->fielding_posts.baseman[BASE_HOME];
        const Vector3D catch_bench = (catch_team == 0) ? fp->home_bench : fp->away_bench;
        m->players[pitcher_id].body.location = (Vector3D){catch_bench.x, BALL_HEIGHT_WITH_PLAYER, catch_bench.z - 2.0f};
        m->ball.holder = pitcher_id;
        m->ball.visible = 0;
        m->ball.moving = 0;
        m->ball.location = m->players[pitcher_id].body.location;

        r->referee.end_of_inning_state = END_INNING_STATE_DETECTED;
        return_play_begin_if_needed(m, fp, r);
        ASSERT_EQ(RETURN_BREAK_EXIT, (int)m->return_play.kind, "entered RETURN_BREAK_EXIT");

        int dropped_at_bench = 0;
        for (int t = 0; t < 200; t++) {
            return_play_step(m, fp);
            if (m->return_play.arrived[pitcher_id]) {
                if (player_wears_glove(m, pitcher_id) == 0 && m->ball.holder == -1) {
                    dropped_at_bench = 1;
                }
                break;
            }
        }
        ASSERT_EQ(1, dropped_at_bench, "fielder reaching dugout during break exit drops glove and carried ball");
        while (!m->return_play.finished && m->return_play.phase_ticks < 1700) {
            return_play_step(m, fp);
        }
        ASSERT(m->return_play.finished, "the break walk finishes");
        for (int pid = 0; pid < TOTAL_PLAYERS; pid++) {
            ASSERT(m->return_play.arrived[pid], "the break holds for the outfielders to reach their dugouts");
        }
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

/**
 * CONTRACT: Every entry onto the field is a walk from the dugouts or hutunkeitto. Walked to the end and skipped on
 * its first tick, the entrance reaches the byte-identical World, in normal play and in the contest; nobody pops on
 * the tick it ends; and the legal world the entry built is the one play begins with.
 */
int test_entrance_walked_and_skipped_reach_identical_world(void)
{
    for (int variant = 0; variant < 6; variant++) {
        const int contest = variant % 2;
        const EntranceFormation formation = variant < 2 ? ENTRANCE_DUGOUTS : ENTRANCE_TOSS;
        ScenarioContext* walked = create_scenario();
        ScenarioContext* skipped = create_scenario();
        MatchSession* m = walked->state->match;
        GameRulesState* r = walked->state->rules;
        const FieldPositions* field = walked->state->field_positions;
        if (contest) {
            r->scoreboard.period = 4;
            r->scoreboard.inning = 0;
            r->scoreboard.pair_count = 3;
            for (int t = 0; t < 2; t++) {
                for (int k = 0; k < 3; k++) {
                    r->scoreboard.teams[t].batter_runner_indices[0][k] = k;
                    r->scoreboard.teams[t].batter_runner_indices[1][k] = k + 3;
                }
            }
            r->homerun_contest.pair_index = 0;
        }

        const int captain_slots[2] = {2, 4};
        if (formation == ENTRANCE_TOSS) {
            r->scoreboard.plays_first = (variant - 2) / 2;
            for (int side = 0; side < 2; side++) {
                r->scoreboard.teams[side].batter_order[captain_slots[side]] = 0;
                r->scoreboard.teams[side].batter_order[0] = captain_slots[side];
                if (contest) {
                    for (int role = 0; role < 2; role++) {
                        for (int pair = 0; pair < 3; pair++) {
                            int* slot = &r->scoreboard.teams[side].batter_runner_indices[role][pair];
                            if (*slot == captain_slots[side])
                                *slot = 0;
                            else if (*slot == 0)
                                *slot = captain_slots[side];
                        }
                    }
                }
            }
        }
        engine_enter_field(m, r, field, walked->state->match_rosters, formation);
        ASSERT_EQ(RETURN_ENTRANCE, (int)m->return_play.kind, "entering the field begins the walk-out");
        const int fielding_captain = team_player_id(1 - m->batting_team, captain_slots[1 - m->batting_team]);
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            const int side = player_team(i);
            const bool at_toss = formation == ENTRANCE_TOSS && player_slot(i) == captain_slots[side];
            const FieldFigure toss = field_toss_captain(side);
            const Vector3D spot = at_toss ? toss.position : reset_dugout_spot(field, i);
            ASSERT(vec3_distance_xz(&spot, &m->players[i].body.location) < 1e-4f, "players start at their own spots");
            if (at_toss) {
                ASSERT(!player_wears_glove(m, i) && !player_holds_bat(m, i), "the two captains start bare-handed");
                ASSERT(
                    vec3_distance_xz(&toss.facing, &m->players[i].body.orientation) < 1e-4f,
                    "the captain still faces the toss"
                );
            }
            const ReturnBenchStage expected =
                at_toss && i == fielding_captain ? RETURN_BENCH_PENDING : RETURN_BENCH_NONE;
            ASSERT_EQ((int)expected, (int)m->return_play.bench_stage[i], "only the fielding captain fetches gear");
        }
        const GameRulesState legal_at_entry = *r;
        clone_world(walked, skipped);

        Vector3D before_reset[TOTAL_PLAYERS];
        int ticks = 0;
        bool exchanged = false;
        while (m->return_play.kind == RETURN_ENTRANCE && ticks < 2000) {
            ASSERT(!m->ball.visible && !m->ball.moving, "the pallopoika holds the fresh ball out of sight meanwhile");
            if (formation == ENTRANCE_TOSS && m->return_play.bench_stage[fielding_captain] == RETURN_BENCH_DONE &&
                !exchanged) {
                const Vector3D stall = reset_dugout_spot(field, fielding_captain);
                ASSERT(
                    vec3_distance_xz(&stall, &m->players[fielding_captain].body.location) < 1e-4f,
                    "the captain picks his glove up at his own dugout"
                );
                exchanged = true;
            }
            if (formation == ENTRANCE_TOSS)
                ASSERT(player_wears_glove(m, fielding_captain) == exchanged, "the glove follows the dugout exchange");
            for (int i = 0; i < TOTAL_PLAYERS; i++) {
                before_reset[i] = m->players[i].body.location;
            }
            simulate_frames(walked, 1);
            ticks++;
        }
        ASSERT_EQ(RETURN_NONE, (int)m->return_play.kind, "the walk-out ends");
        ASSERT(ticks < 1700, "the teams arrive before the deadline");
        ASSERT(formation == ENTRANCE_DUGOUTS || exchanged, "the fielding captain actually visits his dugout");
        ASSERT_EQ(1, (int)walked->state->tick_facts.world_reset, "the half-inning is built again as they arrive");
        ASSERT_EQ(1, (int)walked->state->tick_facts.return_completed_smoothly, "a walked entrance is seamless");
        ASSERT(m->ball.visible && m->ball.moving, "and his toss is in the air as play begins");
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            ASSERT(
                vec3_distance_xz(&before_reset[i], &m->players[i].body.location) < 0.01f,
                "every player already stands where the half-inning puts him (zero pop)"
            );
        }
        ASSERT(
            memcmp(&legal_at_entry, r, sizeof(GameRulesState)) == 0,
            "the referee rules on nothing while the teams walk out"
        );

        intent_push(&skipped->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
        simulate_frames(skipped, 1);
        ASSERT_EQ(RETURN_NONE, (int)skipped->state->match->return_play.kind, "a skip ends the walk-out at once");
        ASSERT_EQ(0, (int)skipped->state->tick_facts.return_completed_smoothly, "a skipped entrance is a cut");
        ASSERT(worlds_byte_identical(walked, skipped), "walked and skipped entrances reach byte-identical World");

        cleanup_scenario(walked);
        cleanup_scenario(skipped);
    }
    return TEST_PASSED;
}

/**
 * CONTRACT: When the half-inning that ends also ends the match, the referee announces it, the winners walk into
 * their voittorinki round home plate and turn to its centre, everyone else walks to his own dugout spot, and the
 * celebration lingers before the match hands over to its end screen.
 */
int test_match_end_gathers_the_winners_in_their_voittorinki(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;
    r->scoreboard.half_innings_in_period = 4;
    r->scoreboard.period = 1;
    r->scoreboard.inning = 7; // Team 1 bats the last half-inning of the second period, Team 0 leads both periods
    test_record_completed_score(&r->record, 0, 2, 1);
    scenario_set_phase_score(ctx, 3, 1);
    reset_for_new_half_inning(m, field, ctx->state->match_rosters, r);
    initialize_referee_from_physical_state(ctx);

    ctx->state->change_screen = 0;
    r->half_inning.outs = 3;
    simulate_frames(ctx, 1);
    ASSERT_EQ(EVENT_MATCH_ENDING, (int)ctx->state->announcement, "the referee announces the end of the match");
    ASSERT_EQ(RETURN_MATCH_END, (int)m->return_play.kind, "the match end is its own return");

    int ticks = 0;
    int linger = 0;
    while (ctx->state->change_screen == 0 && ticks < 3000) {
        simulate_frames(ctx, 1);
        ticks++;
        if (m->return_play.kind == RETURN_MATCH_END && m->return_play.arrived_ticks > 0) linger++;
        if (m->return_play.kind == RETURN_MATCH_END && m->return_play.arrived_ticks == 1) {
            for (int i = 0; i < TOTAL_PLAYERS; i++) {
                const PlayerInfo* p = &m->players[i];
                if (player_team(i) == 0) {
                    const float d = vec3_distance_xz(&p->body.location, &field->pitch_plate);
                    ASSERT(fabsf(d - 2.70f) < 0.05f, "a winner stands in the ring round home plate");
                    const float facing = p->body.orientation.x * (field->pitch_plate.x - p->body.location.x) +
                                         p->body.orientation.z * (field->pitch_plate.z - p->body.location.z);
                    ASSERT(facing > 0.0f, "a winner faces the ring's centre");
                } else {
                    const Vector3D spot = reset_dugout_spot(field, i);
                    ASSERT(
                        vec3_distance_xz(&spot, &p->body.location) < 0.05f, "the others stand at their dugout spots"
                    );
                }
            }
        }
    }
    ASSERT_EQ(1, ctx->state->change_screen, "the match hands over to its end screen");
    ASSERT(linger >= 500, "the celebration lingers once everyone has gathered");
    ASSERT_EQ(0, ctx->state->game_conclusion->winner, "and Team 0 won it");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// The last out of a phase, a period's or a match Team 0 has won, called with everyone where the play left him: a runner
// between bases, a fielder far out, and the ball loose or in his hand.
static ScenarioContext* phase_ended_mid_play(ReturnKind closing, int ball_in_hand)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    r->scoreboard.half_innings_in_period = 4;
    r->scoreboard.period = closing == RETURN_MATCH_END;
    r->scoreboard.inning = closing == RETURN_MATCH_END ? 7 : 3;
    if (closing == RETURN_MATCH_END) test_record_completed_score(&r->record, 0, 2, 1);
    scenario_set_phase_score(ctx, 3, 1);
    reset_for_new_half_inning(m, ctx->state->field_positions, ctx->state->match_rosters, r);
    initialize_referee_from_physical_state(ctx);
    ctx->state->change_screen = 0;

    const int fielder = team_player_begin(1 - m->batting_team) + 5;
    m->players[fielder].body.location = (Vector3D){-26.0f, BALL_HEIGHT_WITH_PLAYER, -58.0f};
    m->players[team_player_begin(m->batting_team)].body.location = (Vector3D){4.0f, BALL_HEIGHT_WITH_PLAYER, -34.0f};
    m->ball.velocity = (Vector3D){0.0f, 0.0f, 0.0f};
    if (ball_in_hand) {
        m->ball.holder = fielder;
        m->ball.moving = 0;
    } else {
        m->ball.location = (Vector3D){5.0f, 6.0f, -30.0f};
        m->ball.velocity = (Vector3D){0.1f, 0.1f, -0.3f};
        m->ball.moving = 1;
        m->ball.on_ground = 0;
        m->ball.reaction_ticks = 60;
    }
    r->half_inning.outs = 3;
    simulate_frames(ctx, 1);
    return ctx;
}

/**
 * CONTRACT: A phase's last walk skipped is that walk walked, at a break as at the match's end: whenever the skip comes,
 * both reach the byte-identical World, with every body and the ball at rest where the walk led, so nothing drawn
 * between two ticks can move once the engine has stopped, and nobody in his dugout carries a glove or a bat.
 */
int test_phase_end_walked_and_skipped_reach_identical_world(void)
{
    for (int run = 0; run < 4; run++) {
        const ReturnKind closing = run < 2 ? RETURN_BREAK_EXIT : RETURN_MATCH_END;
        ScenarioContext* walked = phase_ended_mid_play(closing, run % 2);
        MatchSession* m = walked->state->match;
        ASSERT_EQ(closing, (int)m->return_play.kind, "setup: the walk that closes the phase is under way");

        static const int SKIP_AFTER[] = {0, 10, 200, 500};
        ScenarioContext* skipped[4];
        int forked = 0;
        for (int tick = 0; walked->state->change_screen == 0 && tick < 4000; tick++) {
            if (forked < 4 && tick == SKIP_AFTER[forked]) {
                skipped[forked] = create_scenario();
                clone_world(walked, skipped[forked]);
                skipped[forked]->state->change_screen = 0;
                forked++;
            }
            simulate_frames(walked, 1);
        }
        ASSERT_EQ(4, forked, "every skip is asked for while the walk is under way");
        ASSERT_EQ(1, walked->state->change_screen, "the walked end hands over to its card");
        ASSERT_EQ(closing, (int)m->return_play.kind, "and the World rests as that walk left it");
        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            ASSERT(!player_holds_bat(m, i), "the bat is put away");
            const Vector3D spot = reset_dugout_spot(walked->state->field_positions, i);
            const Vector3D at = m->players[i].body.location;
            if (at.x == spot.x && at.z == spot.z) ASSERT(!player_wears_glove(m, i), "and in the dugouts the gloves");
        }

        for (int k = 0; k < forked; k++) {
            StateInfo* st = skipped[k]->state;
            intent_push(&st->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
            simulate_frames(skipped[k], 1);
            ASSERT_EQ(1, st->change_screen, "a skip ends the phase at once");
            ASSERT_EQ(1, st->match->return_play.finished, "with no walk left under way");
            for (int i = 0; i < TOTAL_PLAYERS; i++) {
                const PlayerBody* body = &st->match->players[i].body;
                ASSERT(
                    memcmp(&body->location, &body->previous_location, sizeof(Vector3D)) == 0, "nobody is left mid-step"
                );
            }
            ASSERT(
                memcmp(&st->match->ball.location, &st->match->ball.previous_location, sizeof(Vector3D)) == 0,
                "nor the ball in mid-flight"
            );
            ASSERT(worlds_byte_identical(walked, skipped[k]), "walked and skipped ends reach byte-identical World");
            cleanup_scenario(skipped[k]);
        }
        cleanup_scenario(walked);
    }
    return TEST_PASSED;
}
