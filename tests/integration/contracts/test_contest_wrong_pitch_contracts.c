#include "scenario_builder.h"
#include "rules_state.h"
#include "intents.h"
#include "intent_channel.h"
#include "world.h"
#include "actions/pitching_system.h"
#include "player_view.h"
#include "rules_pure/player_utils.h"
#include "test_helpers.h"
#include "all_contracts.h"

/*
 * §8 Home-run contest (*kotiutuskilpailu*) wrong-pitch contracts:
 *   - 1st wrong pitch never offers a free walk (even if no runner is on 3rd: batter never gets §26's 1-ball walk).
 *   - 2nd wrong pitch offers a free walk to the 3rd-base runner; accepting awards 1 run and ends the pair
 *     immediately (closing at_bat.cycle so no zombie pitch can begin during HR_PAIR_STATE_DETECTED);
 *     declining closes the offer, preserves balls == 2, and keeps the pair alive.
 *   - 3rd wrong pitch directly awards 2 runs (runner + batter) with no offer, closes at_bat.cycle, and ends the pair.
 *   - Walk-off and last-pair upgrades preserve both runs (§8) and emit EVENT_DECISIVE_RUN / EVENT_TWO_RUNS_SCORED.
 */

static ScenarioContext* contest_wrong_pitch_ctx(int inning, int pair_index, int pair_count, int initial_balls)
{
    ScenarioContext* ctx = create_scenario();
    Scoreboard* sb = &ctx->state->rules->scoreboard;
    sb->period = 4;
    sb->inning = inning;
    sb->pair_count = pair_count;
    ctx->state->rules->homerun_contest.pair_index = pair_index;
    ctx->state->rules->half_inning.balls = initial_balls;

    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    setup_pitcher_ready(ctx);

    initialize_referee_from_physical_state(ctx);
    snapshot_pitch_start_state(ctx);
    return ctx;
}

static void resolve_wrong_pitch_on_next_tick(ScenarioContext* ctx)
{
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    m->ball.holder = -1;
    m->ball.pitch_in_flight = 1;
    m->ball.location.x = PLATE_WIDTH + 1.0f;
    m->ball.location.y = 0.0f;
    m->ball.location.z = 0.0f;
    m->ball.velocity = (Vector3D){0.0f, -0.1f, 0.0f};
    r->between_pitch.pitch_result = PITCH_RESULT_NONE;
    r->between_pitch.bat_outcome = BAT_OUTCOME_NONE;
    r->between_pitch.has_ball_hit_ground = 0;
    m->events.ball_hit_ground = 1;
}

int test_contest_first_wrong_pitch_never_offers_free_walk(void)
{
    // Subcase A: normal contest pair (runner on 3rd, batter at home), 1st wrong pitch.
    {
        ScenarioContext* ctx = contest_wrong_pitch_ctx(0, 0, 5, 0);
        resolve_wrong_pitch_on_next_tick(ctx);
        simulate_frames(ctx, 1);

        ASSERT_EQ(1, ctx->state->rules->half_inning.balls, "1st wrong pitch increments balls to 1");
        ASSERT_EQ(0, ctx->state->match->offers.free_walk, "1st wrong pitch in contest must not offer a free walk");
        ASSERT_EQ(-1, ctx->state->match->free_walk.runner, "1st wrong pitch leaves free_walk.runner == -1");
        ASSERT_EQ(HR_PAIR_STATE_NONE, (int)ctx->state->rules->referee.next_pair_state, "pair stays active");
        cleanup_scenario(ctx);
    }

    // Subcase B: runner already out, only batter at home — must NOT fall back to §26's 1-ball empty-field walk.
    {
        ScenarioContext* ctx = contest_wrong_pitch_ctx(0, 0, 5, 0);
        ctx->state->match->players[0].batting.presence.state = PLAYER_STATE_OUT;
        ctx->state->match->players[0].batting.presence.base_id = BASE_NONE;
        ctx->state->rules->referee.batting_players[0].status = PLAYER_STATUS_OUT;
        ctx->state->rules->referee.batting_players[0].current_safety_base = BASE_NONE;

        resolve_wrong_pitch_on_next_tick(ctx);
        simulate_frames(ctx, 1);

        ASSERT_EQ(0, ctx->state->match->offers.free_walk, "contest batter at home must never get a 1-ball free walk");
        ASSERT_EQ(-1, ctx->state->match->free_walk.runner, "no free-walk runner entitled");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

int test_contest_second_wrong_pitch_offers_walk_and_accept_ends_pair(void)
{
    ScenarioContext* ctx = contest_wrong_pitch_ctx(0, 0, 5, 1);
    const int batting_team = get_batting_team_index(&ctx->state->rules->scoreboard);

    resolve_wrong_pitch_on_next_tick(ctx);
    simulate_frames(ctx, 1);

    ASSERT_EQ(2, ctx->state->rules->half_inning.balls, "2nd wrong pitch increments balls to 2");
    ASSERT_EQ(1, ctx->state->match->offers.free_walk, "2nd wrong pitch in contest offers a free walk");
    ASSERT_EQ(0, ctx->state->match->free_walk.runner, "free walk names the 3rd-base runner");
    ASSERT_EQ(BASE_THIRD, (int)ctx->state->match->free_walk.from, "free walk source base is BASE_THIRD");

    // Gate must refuse pitches while the contest free-walk offer is open (even once batter is ready).
    give_ball_to_pitcher(ctx);
    ctx->state->match->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH;
    Permission p = pitch_may_begin(
        ctx->state->match, &ctx->state->rules->referee, ctx->state->rules->half_inning.strikes,
        ctx->state->rules->half_inning.pitch_rights
    );
    ASSERT_EQ(0, p.allowed, "lukkari cannot pitch while contest free-walk offer is open");
    ASSERT_EQ(RULE_PITCH_NOT_DURING_FREE_WALK_OFFER, (int)p.denied_by, "refusal names free-walk offer rule");

    // Accept the free walk: 1 run, pair ends immediately, at_bat.cycle closes so no zombie pitch can begin.
    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 1}}
    );
    simulate_frames(ctx, 1);

    ASSERT_EQ(0, ctx->state->match->offers.free_walk, "offer closes on accept");
    ASSERT_EQ(1, ctx->state->rules->scoreboard.teams[batting_team].runs, "accepting 2-wrong walk awards 1 run");
    ASSERT_EQ(0, ctx->state->rules->half_inning.balls, "balls resets to 0 after accepted walk");
    ASSERT_EQ(EVENT_RUN_SCORED, (int)ctx->state->announcement, "accepting 2-wrong walk announces EVENT_RUN_SCORED");
    ASSERT_EQ(1, ctx->state->rules->referee.batting_players[0].has_scored, "3rd-base runner is marked has_scored");
    ASSERT_EQ(
        PLAYER_STATE_SCORED, (int)ctx->state->match->players[0].batting.presence.state,
        "runner transitions to PLAYER_STATE_SCORED"
    );
    ASSERT_EQ(
        HR_PAIR_STATE_DETECTED, (int)ctx->state->rules->referee.next_pair_state,
        "accepting contest walk enters HR_PAIR_STATE_DETECTED immediately"
    );
    ASSERT_EQ(1, ctx->state->rules->homerun_contest.pair_index, "pair_index advances to 1");
    ASSERT_EQ(
        BATTING_CYCLE_CLOSED, (int)ctx->state->match->at_bat.cycle,
        "at_bat.cycle closes so no zombie pitch can begin during grace window"
    );

    Permission after = pitch_may_begin(
        ctx->state->match, &ctx->state->rules->referee, ctx->state->rules->half_inning.strikes,
        ctx->state->rules->half_inning.pitch_rights
    );
    ASSERT_EQ(0, after.allowed, "lukkari cannot pitch during HR_PAIR_STATE_DETECTED grace window");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_contest_second_wrong_pitch_decline_preserves_balls_and_pair(void)
{
    ScenarioContext* ctx = contest_wrong_pitch_ctx(1, 4, 5, 1);
    const int batting_team = get_batting_team_index(&ctx->state->rules->scoreboard);

    resolve_wrong_pitch_on_next_tick(ctx);
    simulate_frames(ctx, 1);
    ASSERT_EQ(1, ctx->state->match->offers.free_walk, "2nd wrong pitch raises free-walk offer");

    // Decline the free walk (e.g. last pair trailing by 2, chasing 2 runs).
    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 0}}
    );
    simulate_frames(ctx, 1);

    ASSERT_EQ(0, ctx->state->match->offers.free_walk, "offer closes on decline");
    ASSERT_EQ(2, ctx->state->rules->half_inning.balls, "balls stays at 2 after declining");
    ASSERT_EQ(0, ctx->state->rules->scoreboard.teams[batting_team].runs, "declining awards 0 runs");
    ASSERT_EQ(0, ctx->state->rules->referee.batting_players[0].has_scored, "runner stays active on 3rd");
    ASSERT_EQ(HR_PAIR_STATE_NONE, (int)ctx->state->rules->referee.next_pair_state, "pair stays active");
    ASSERT_EQ(4, ctx->state->rules->homerun_contest.pair_index, "pair_index stays on Pair 4");
    ASSERT_TRUE(ctx->state->match->at_bat.cycle != BATTING_CYCLE_CLOSED, "batter turn stays open after declining");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_contest_third_wrong_pitch_awards_two_runs_directly_no_offer(void)
{
    ScenarioContext* ctx = contest_wrong_pitch_ctx(0, 0, 5, 2);
    const int batting_team = get_batting_team_index(&ctx->state->rules->scoreboard);

    resolve_wrong_pitch_on_next_tick(ctx);
    simulate_frames(ctx, 1);

    ASSERT_EQ(0, ctx->state->match->offers.free_walk, "3rd wrong pitch awards directly with no free-walk offer");
    ASSERT_EQ(2, ctx->state->rules->scoreboard.teams[batting_team].runs, "3rd wrong pitch awards 2 runs immediately");
    ASSERT_EQ(0, ctx->state->rules->half_inning.balls, "balls resets to 0 after 3-wrong award");
    ASSERT_EQ(EVENT_TWO_RUNS_SCORED, (int)ctx->state->announcement, "3rd wrong pitch announces EVENT_TWO_RUNS_SCORED");
    ASSERT_EQ(1, ctx->state->rules->referee.batting_players[0].has_scored, "runner is marked has_scored");
    ASSERT_EQ(1, ctx->state->rules->referee.batting_players[1].has_scored, "batter is marked has_scored");
    ASSERT_EQ(
        PLAYER_STATE_SCORED, (int)ctx->state->match->players[0].batting.presence.state,
        "runner transitions to PLAYER_STATE_SCORED"
    );
    ASSERT_EQ(
        PLAYER_STATE_SCORED, (int)ctx->state->match->players[1].batting.presence.state,
        "batter transitions to PLAYER_STATE_SCORED"
    );
    ASSERT_EQ(
        BATTING_CYCLE_CLOSED, (int)ctx->state->match->at_bat.cycle, "batter scoring closes at_bat.cycle immediately"
    );
    ASSERT_EQ(
        HR_PAIR_STATE_DETECTED, (int)ctx->state->rules->referee.next_pair_state,
        "3rd wrong pitch enters HR_PAIR_STATE_DETECTED immediately"
    );
    ASSERT_EQ(1, ctx->state->rules->homerun_contest.pair_index, "pair_index advances to 1");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_contest_wrong_pitch_walkoff_and_last_pair_upgrades(void)
{
    // Subcase A: bottom half (inning 1), tied 2-2 -> accepting 2-wrong walk wins match (EVENT_DECISIVE_RUN).
    {
        ScenarioContext* ctx = contest_wrong_pitch_ctx(1, 2, 5, 1);
        Scoreboard* sb = &ctx->state->rules->scoreboard;
        const int bat = get_batting_team_index(sb);
        const int fld = (bat + 1) % 2;
        sb->teams[bat].runs = 2;
        sb->teams[fld].runs = 2;

        resolve_wrong_pitch_on_next_tick(ctx);
        simulate_frames(ctx, 1);
        ASSERT_EQ(1, ctx->state->match->offers.free_walk, "walk-off 2nd wrong pitch offers free walk");

        intent_push(
            &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 1}}
        );
        simulate_frames(ctx, 1);

        ASSERT_EQ(3, sb->teams[bat].runs, "walk-off free walk scores 1 run");
        ASSERT_EQ(1, ctx->state->rules->half_inning.end_period, "end_period set on walk-off run");
        ASSERT_EQ(
            END_INNING_STATE_DETECTED, (int)ctx->state->rules->referee.end_of_inning_state,
            "walk-off walk enters END_INNING_STATE_DETECTED"
        );
        ASSERT_EQ(
            HR_PAIR_STATE_NONE, (int)ctx->state->rules->referee.next_pair_state, "pair state subsumed by walkoff"
        );
        ASSERT_EQ(EVENT_DECISIVE_RUN, (int)ctx->state->announcement, "walk-off free walk emits EVENT_DECISIVE_RUN");
        cleanup_scenario(ctx);
    }

    // Subcase B: bottom half (inning 1), trailing 1-2 -> 3rd wrong pitch awards BOTH runs (3-2) and wins!
    {
        ScenarioContext* ctx = contest_wrong_pitch_ctx(1, 3, 5, 2);
        Scoreboard* sb = &ctx->state->rules->scoreboard;
        const int bat = get_batting_team_index(sb);
        const int fld = (bat + 1) % 2;
        sb->teams[bat].runs = 1;
        sb->teams[fld].runs = 2;

        resolve_wrong_pitch_on_next_tick(ctx);
        simulate_frames(ctx, 1);

        ASSERT_EQ(3, sb->teams[bat].runs, "§8: both runs from 3rd wrong pitch count on the walk-off play (1 -> 3)");
        ASSERT_EQ(1, ctx->state->rules->half_inning.end_period, "end_period set on walk-off 2-run award");
        ASSERT_EQ(
            END_INNING_STATE_DETECTED, (int)ctx->state->rules->referee.end_of_inning_state,
            "walk-off 3-wrong enters END_INNING_STATE_DETECTED"
        );
        ASSERT_EQ(HR_PAIR_STATE_NONE, (int)ctx->state->rules->referee.next_pair_state, "pair state subsumed");
        ASSERT_EQ(EVENT_DECISIVE_RUN, (int)ctx->state->announcement, "walk-off 3-wrong emits EVENT_DECISIVE_RUN");
        cleanup_scenario(ctx);
    }

    // Subcase C: top half (inning 0), last pair (4/5) -> 3rd wrong pitch upgrades to END_INNING_STATE_DETECTED
    // and preserves EVENT_TWO_RUNS_SCORED.
    {
        ScenarioContext* ctx = contest_wrong_pitch_ctx(0, 4, 5, 2);
        Scoreboard* sb = &ctx->state->rules->scoreboard;
        const int bat = get_batting_team_index(sb);

        resolve_wrong_pitch_on_next_tick(ctx);
        simulate_frames(ctx, 1);

        ASSERT_EQ(2, sb->teams[bat].runs, "last-pair 3rd wrong pitch awards 2 runs");
        ASSERT_EQ(5, ctx->state->rules->homerun_contest.pair_index, "pair_index advances to pair_count");
        ASSERT_EQ(
            END_INNING_STATE_DETECTED, (int)ctx->state->rules->referee.end_of_inning_state,
            "last-pair 3rd wrong pitch upgrades directly to END_INNING_STATE_DETECTED"
        );
        ASSERT_EQ(HR_PAIR_STATE_NONE, (int)ctx->state->rules->referee.next_pair_state, "pair state subsumed");
        ASSERT_EQ(
            EVENT_TWO_RUNS_SCORED, (int)ctx->state->announcement,
            "non-walkoff last-pair 3-wrong preserves EVENT_TWO_RUNS_SCORED"
        );
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

int test_contest_pair_end_finishes_swing_animation_without_allowing_new_pitch(void)
{
    ScenarioContext* ctx = contest_wrong_pitch_ctx(0, 0, 5, 1);
    MatchSession* m = ctx->state->match;
    PlayerView view;
    player_view_init(&view, m);

    // Batter is mid-withdrawal (BATTING_CYCLE_FACING_PITCH, drawing the bat back in PLAYER_ANIM_WITHDRAW)
    // right as the 2nd wrong pitch lands and the batting side accepts the free walk.
    m->at_bat.cycle = BATTING_CYCLE_FACING_PITCH;
    m->at_bat.flight_clock_running = 1;
    m->at_bat.flight_frame = 85;
    m->at_bat.swing.contact_frame = 80;
    m->at_bat.swing_started = 1;
    m->at_bat.swing_stopped = 1;
    view.players[1] = (PlayerAnimation){
        .model = PLAYER_ANIM_WITHDRAW, .frame_tick = 65, .frame_count = BATTING_FRAMES, .ticks_per_frame = 3
    };

    resolve_wrong_pitch_on_next_tick(ctx);
    simulate_frames(ctx, 1);
    player_view_after_tick(&view, &ctx->state->tick_facts);
    ASSERT_EQ(1, m->offers.free_walk, "setup: 2nd wrong pitch raises free-walk offer");

    // Accept the free walk -> enters HR_PAIR_STATE_DETECTED while batter is still in follow-through.
    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 1}}
    );
    simulate_frames(ctx, 1);
    player_view_after_tick(&view, &ctx->state->tick_facts);
    ASSERT_EQ(HR_PAIR_STATE_DETECTED, (int)ctx->state->rules->referee.next_pair_state, "pair ends on accepted walk");

    // Pitch must still be refused throughout the follow-through and grace window.
    int pitcher = m->fielding_posts.baseman[BASE_HOME];
    m->ball.holder = pitcher;
    m->players[pitcher].fielding.near_home = 1;
    Permission during_follow = pitch_may_begin(
        m, &ctx->state->rules->referee, ctx->state->rules->half_inning.strikes,
        ctx->state->rules->half_inning.pitch_rights
    );
    ASSERT_EQ(0, during_follow.allowed, "no zombie pitch may begin during follow-through of ended contest pair");

    // Step through the remaining follow-through and walk-back (~45 ticks): the batter must NOT
    // freeze in PLAYER_ANIM_WITHDRAW — they must finish cleanly back to PLAYER_ANIM_BATTER_READY,
    // and at_bat.cycle must then close so no pitch can begin for the rest of the grace window.
    int reached_ready = 0;
    for (int f = 0; f < 120; f++) {
        simulate_frames(ctx, 1);
        player_view_after_tick(&view, &ctx->state->tick_facts);
        Permission p = pitch_may_begin(
            m, &ctx->state->rules->referee, ctx->state->rules->half_inning.strikes,
            ctx->state->rules->half_inning.pitch_rights
        );
        ASSERT_EQ(0, p.allowed, "pitch must stay blocked on every tick of the ended contest pair grace window");
        if (view.players[1].model == PLAYER_ANIM_BATTER_READY) {
            reached_ready = 1;
            break;
        }
    }

    ASSERT_EQ(
        1, reached_ready, "contest pair end must let the in-progress batting animation finish instead of freezing"
    );
    ASSERT_EQ(
        BATTING_CYCLE_CLOSED, (int)m->at_bat.cycle,
        "after follow-through settles back to ready pose, at_bat.cycle closes for the grace window"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
