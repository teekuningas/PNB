#include "scenario_builder.h"
#include "test_helpers.h"
#include "all_contracts.h"
#include "ai/ai_captain.h"
#include "ai/ai_controller.h"
#include "ai/ai_memory.h"
#include "ai/batting_ai.h"
#include "ai/catching_ai.h"
#include "ai/play_judge.h"
#include "body_step.h"
#include "field_layout.h"
#include "runner_paths.h"
#include "actions_pure/batting_physics.h"
#include "actions_pure/pitching_physics.h"
#include "actions_pure/swing_geometry.h"
#include "ball_catch.h"
#include "ball_flight.h"
#include "ball_physics.h"
#include "fielding.h"
#include "formations.h"
#include "intent_channel.h"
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
        ctx->state->match, ctx->state->rules, ctx->state->field_positions, &clock,
        (BattingStake){.tries_left = tries_left}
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
            simulate(m, ctx->state->field_positions, NO_FIELDER_ORDER, false, false);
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
    initialize_referee_from_physical_state(ctx);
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
    initialize_referee_from_physical_state(ctx);
    ASSERT(!plan_with(ctx, 1000.0f, 60.0f, 3).goes[ON_FIRST], "nobody leaves his base under a ball to be caught");
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.1f);
    ctx->state->rules->referee.batting_players[ON_FIRST].current_safety_base = BASE_FIRST;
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
    initialize_referee_from_physical_state(ctx);
    RunningPlan both = plan_with(ctx, 1000.0f, 0.0f, 3);
    ASSERT(both.goes[ON_FIRST] && both.goes[ON_SECOND], "with time for both, both go");

    BallClock clock = ball_at_every_base_after(1000.0f);
    clock.to[BASE_THIRD].ticks = runner_ticks_forward(m, field, ON_SECOND) - 1.0f;
    const RunningPlan plan = judge_running(m, ctx->state->rules, field, &clock, (BattingStake){.tries_left = 3});
    ASSERT(!plan.goes[ON_SECOND], "the lead man stays when the ball would beat him");
    ASSERT(!plan.goes[ON_FIRST], "and the man behind has nowhere to go");
    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 1: burning a doomed runner after a koppi (§36).
// Even when the runner is much closer to his old base (1st) than to 2nd, WOUND_PENDING means he has
// no safe base behind him — the defence must burn him at 2nd rather than thinking he can retreat and
// throwing home past him.
int test_position_burn_doomed_runner_after_koppi(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.2f);
    initialize_referee_from_physical_state(ctx);
    r->referee.batting_players[ON_FIRST].status = PLAYER_STATUS_WOUND_PENDING;
    r->referee.batting_players[ON_FIRST].current_safety_base = BASE_NONE;

    // Fielder in deep mid-field holds the ball; 2nd baseman stands ready on 2nd base.
    const int catch_begin = team_player_begin((m->batting_team + 1) % 2);
    const int holder = catch_begin + 6; // 2-polttaja
    const int second_man = m->fielding_posts.baseman[BASE_SECOND];
    m->players[holder].body.location = (Vector3D){0.0f, 0.0f, -45.0f};
    m->players[second_man].body.location = field->second_base_post;
    m->ball.holder = holder;
    m->ball.location = m->players[holder].body.location;
    m->ball.location.y = BALL_HEIGHT_WITH_PLAYER;

    const BallClock clock = read_ball_clock(m, field);
    ASSERT_EQ(
        BASE_SECOND, judge_best_burn(m, r, field, &clock, true),
        "judge burns the koppi-doomed runner at 2nd even though he is near 1st"
    );

    AIControllerState ai;
    init_ai_controller(&ai, 1u);
    const AICatchingPlan plan = {.formation = FORMATION_AUTO, .pitch_power = 0.2f, .pickoff_leads = 1};
    IntentChannel ch = {0};
    update_catching_ai(m, r, field, &plan, &ai.minds[1], &ch);
    BaseID thrown = BASE_NONE;
    for (int i = 0; i < ch.count; i++) {
        if (ch.message[i].kind == INTENT_THROW_TARGET) thrown = ch.message[i].as.throw_target.base;
    }
    ASSERT_EQ(BASE_SECOND, thrown, "catching AI throws to 2nd to burn the doomed runner, not home");

    // Batting judge also sees he cannot retreat safely to 1st.
    const RunningPlan bat_plan = judge_running(m, r, field, &clock, (BattingStake){.tries_left = 2});
    ASSERT(bat_plan.goes[ON_FIRST], "batting judge knows a WOUND_PENDING runner has no retreat");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 2: do not throw to an empty base.
// When nobody else can reach the target base before the throw arrives, the carrier runs with the ball
// instead of firing a throw to an empty base.
int test_position_do_not_throw_to_empty_base(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.4f);
    initialize_referee_from_physical_state(ctx);
    r->referee.batting_players[ON_FIRST].status = PLAYER_STATUS_WOUND_PENDING;
    r->referee.batting_players[ON_FIRST].current_safety_base = BASE_NONE;

    // Put the ball holder near 2nd base and move every other fielder far away (deep left outfield).
    const int catch_begin = team_player_begin((m->batting_team + 1) % 2);
    const int holder = catch_begin + 5;
    for (int i = catch_begin; i < catch_begin + ROSTER_SIZE; i++) {
        m->players[i].body.location = (Vector3D){-18.0f, 0.0f, -85.0f};
    }
    m->players[holder].body.location = (Vector3D){field->second_base.x - 12.0f, 0.0f, field->second_base.z};
    m->ball.holder = holder;
    m->ball.location = m->players[holder].body.location;
    m->ball.location.y = BALL_HEIGHT_WITH_PLAYER;

    AIControllerState ai;
    init_ai_controller(&ai, 2u);
    const AICatchingPlan plan = {.formation = FORMATION_AUTO, .pitch_power = 0.2f, .pickoff_leads = 1};
    IntentChannel ch = {0};
    update_catching_ai(m, r, field, &plan, &ai.minds[1], &ch);
    bool threw = false;
    bool moved = false;
    for (int i = 0; i < ch.count; i++) {
        if (ch.message[i].kind == INTENT_THROW_TARGET) threw = true;
        if (ch.message[i].kind == INTENT_MOVE_TARGET) moved = true;
    }
    ASSERT(!threw, "catching AI must not throw to an empty base when no receiver can beat the ball");
    ASSERT(moved, "carrier runs the ball in instead");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 3: two-out priority (§12(1)).
// With two outs, a fast 3rd out at 2nd base ends the half-inning before a runner from 3rd touches home,
// beating a slower or losing throw home; and the batting judge holds any runner who would make the 3rd out.
int test_position_two_outs_burns_fastest_third_out_to_stop_run(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    // 3rd-base runner almost home; 1st-base runner doomed and far from 2nd.
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.25f);
    place_runner_at_base(ctx, 3, BASE_THIRD, 0.75f);
    initialize_referee_from_physical_state(ctx);
    r->half_inning.outs = 2;
    r->referee.batting_players[ON_FIRST].status = PLAYER_STATUS_WOUND_PENDING;
    r->referee.batting_players[ON_FIRST].current_safety_base = BASE_NONE;
    r->referee.batting_players[3].current_safety_base = BASE_THIRD;
    m->players[3].path.waypoint = 1;
    m->players[3].path.going_forward = 1;

    const float home_arrives = runner_ticks_forward(m, field, 3);
    BallClock clock = ball_at_every_base_after(1000.0f);
    clock.to[BASE_HOME].ticks = home_arrives + 10.0f; // cannot beat runner home
    clock.to[BASE_SECOND].ticks = home_arrives - 10.0f; // easy 3rd out before runner crosses home

    ASSERT_EQ(
        BASE_SECOND, judge_best_burn(m, r, field, &clock, true),
        "with two outs, burn the runner at 2nd before 3rd scores to end the half-inning"
    );

    // Even if home is barely burnable later, a much quicker 3rd out at 2nd still takes priority.
    clock.to[BASE_HOME].ticks = home_arrives - 2.0f;
    clock.to[BASE_SECOND].ticks = home_arrives - 15.0f;
    ASSERT_EQ(
        BASE_SECOND, judge_best_burn(m, r, field, &clock, true),
        "with two outs, the quicker guaranteed 3rd out beats a tighter throw home"
    );

    // Batting judge with 2 outs: a 3rd-strike foul ends the half-inning (worth 0), and an active runner on
    // 1st stays rather than running into a 3rd out that would erase 3rd's run.
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    place_runner_at_base(ctx, 3, BASE_THIRD, 0.0f);
    initialize_referee_from_physical_state(ctx);
    r->half_inning.outs = 2;
    ASSERT_FLOAT_EQ(
        0.0f, worth_after_laiton(m, r, field, (BattingStake){.tries_left = 0}), 1e-5f,
        "2-out 3rd-strike laiton ends the half-inning (worth 0)"
    );
    const float first_fwd = runner_ticks_forward(m, field, ON_FIRST);
    const float third_fwd = runner_ticks_forward(m, field, 3);
    BallClock bat_clock = ball_at_every_base_after(1000.0f);
    bat_clock.to[BASE_SECOND].ticks = first_fwd - 10.0f; // would burn 1st before 3rd scores
    bat_clock.to[BASE_HOME].ticks = third_fwd + 20.0f; // 3rd scores safely
    const RunningPlan bat_plan = judge_running(m, r, field, &bat_clock, (BattingStake){.tries_left = 2});
    ASSERT(bat_plan.goes[3], "3rd goes to score");
    ASSERT(!bat_plan.goes[ON_FIRST], "1st holds so he does not trigger a 3rd out that wipes out the run");

    // On the last hit of a home-run contest pair, staying on 3rd ends the pair for 0 runs, so a
    // runner with nothing to lose keeps going home rather than retreating on a 0-vs-0 tie.
    BallClock doomed_home = ball_at_every_base_after(1000.0f);
    doomed_home.to[BASE_HOME].ticks = third_fwd - 10.0f;
    const RunningPlan last_try =
        judge_running(m, r, field, &doomed_home, (BattingStake){.tries_left = 0, .contest = true});
    ASSERT(last_try.goes[3], "contest runner on 3rd with no tries left runs home instead of turning back");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 4: §20(3) pickoff at a runner's own base, and shared tick-error scaling on tolppa vs low pitch.
int test_position_pickoff_leading_runner_and_pitch_timing_law(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    initialize_referee_from_physical_state(ctx);
    // Runner strayed far off 1st base (still holding 1st legally, retreating/leading).
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.35f);
    r->referee.batting_players[ON_FIRST].current_safety_base = BASE_FIRST;
    m->players[ON_FIRST].batting.presence.state = PLAYER_STATE_LEADING;

    const float back_ticks = runner_ticks_back(m, field, ON_FIRST);
    BallClock clock = ball_at_every_base_after(1000.0f);
    clock.to[BASE_FIRST].ticks = back_ticks - 10.0f; // beats runner back to 1st; cannot beat him to 2nd
    ASSERT_EQ(BASE_FIRST, judge_best_burn(m, r, field, &clock, true), "attack leading runner at his own base (§20(3))");
    ASSERT_EQ(BASE_NONE, judge_best_burn(m, r, field, &clock, false), "Easy plan with pickoff disabled ignores lead");

    // Shared meter timing law: the same tick error on the 52-frame bar shifts loft roughly twice as much
    // on a tolppa as on a low pitch, and the pitch aim strike window shrinks by roughly half.
    BallInfo low_p = {
        .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f}, .velocity = pitch_velocity_from_aim(0.05f, 0.0f), .moving = 1
    };
    BallInfo hi_p = {
        .location = {0.0f, BALL_HEIGHT_WITH_PLAYER, 0.0f}, .velocity = pitch_velocity_from_aim(0.95f, 0.0f), .moving = 1
    };
    for (int t = ball_ticks_to_fall_to(low_p, BAT_CONTACT_HEIGHT); t > 0; t--)
        ball_step(&low_p, NULL, false);
    for (int t = ball_ticks_to_fall_to(hi_p, BAT_CONTACT_HEIGHT); t > 0; t--)
        ball_step(&hi_p, NULL, false);
    const float dv = 3.0f / (float)SWING_VERTICAL_SWEEP_FRAMES;
    const float low_loft_err = fabsf(swing_loft_off_level(SWING_VERTICAL_FOCAL + dv, low_p.velocity.y));
    const float hi_loft_err = fabsf(swing_loft_off_level(SWING_VERTICAL_FOCAL + dv, hi_p.velocity.y));
    ASSERT(hi_loft_err > 1.7f * low_loft_err, "same swing tick error causes ~2x loft error on a tolppa");

    const float low_ticks_window =
        pitch_plate_direction_half_width(0.05f) / pitch_direction_per_tick(SWING_VERTICAL_SWEEP_FRAMES);
    const float hi_ticks_window =
        pitch_plate_direction_half_width(0.95f) / pitch_direction_per_tick(SWING_VERTICAL_SWEEP_FRAMES);
    ASSERT(
        low_ticks_window > 1.7f * hi_ticks_window, "pitch aim window in ticks is ~2x wider on low pitch than tolppa"
    );

    // Verify AI pitcher actually misses the plate occasionally on low pitches and far more often on tolppas.
    const int pitcher = m->fielding_posts.baseman[0];
    m->ball.holder = pitcher;
    m->players[pitcher].body.location = m->players[pitcher].body.home_location;
    m->at_bat.cycle = BATTING_CYCLE_AWAITING_PITCH;
    r->half_inning.pitch_rights = PITCH_RIGHTS_GRANTED;
    const int catch_begin = team_player_begin((m->batting_team + 1) % 2);
    for (int i = catch_begin; i < catch_begin + ROSTER_SIZE; i++) {
        if (player_is_fielding(m, i)) m->players[i].body.location = fielder_formation_spot(m, field, i);
    }
    AIControllerState ai;
    init_ai_controller(&ai, 42u);
    int low_balls = 0;
    int hi_balls = 0;
    const float low_half = pitch_plate_direction_half_width(0.15f);
    const float hi_half = pitch_plate_direction_half_width(0.92f);
    for (int k = 0; k < 400; k++) {
        ai.minds[1].batter_ready_timer = 200;
        const AICatchingPlan p_lo = {.formation = FORMATION_AUTO, .pitch_power = 0.15f, .pitch_direction = 0.0f};
        IntentChannel ch = {0};
        update_catching_ai(m, r, field, &p_lo, &ai.minds[1], &ch);
        for (int j = 0; j < ch.count; j++) {
            if (ch.message[j].kind == INTENT_PITCH_AIM && fabsf(ch.message[j].as.pitch_aim.direction) > low_half) {
                low_balls++;
            }
        }
        ai.minds[1].batter_ready_timer = 200;
        const AICatchingPlan p_hi = {.formation = FORMATION_AUTO, .pitch_power = 0.92f, .pitch_direction = 0.0f};
        ch = (IntentChannel){0};
        update_catching_ai(m, r, field, &p_hi, &ai.minds[1], &ch);
        for (int j = 0; j < ch.count; j++) {
            if (ch.message[j].kind == INTENT_PITCH_AIM && fabsf(ch.message[j].as.pitch_aim.direction) > hi_half) {
                hi_balls++;
            }
        }
    }
    ASSERT(low_balls > 0 && low_balls < 60, "low pitches miss the plate occasionally (~2-6%)");
    ASSERT(hi_balls > 3 * low_balls, "tolppas miss the plate far more often than low pitches");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 5: captain hit memory shifts against a repeated batting habit, fades when the batter
// adapts, and stays calm under Easy (memory off).
int test_position_captain_shifts_against_hit_habit(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    AIControllerState ai;
    init_ai_controller(&ai, 7u);
    AIMind* hard = &ai.minds[1];
    hard->dials = ai_dials_for_level(AI_LEVEL_HARD);

    ASSERT_EQ(FORMATION_AUTO, ai_captain_choose_formation(hard), "neutral memory starts in FORMATION_AUTO");

    // Opponent repeatedly pulls flat medium drives down the 3rd-base (left) side.
    for (int k = 0; k < 8; k++) {
        r->between_pitch.bat_outcome = BAT_OUTCOME_NONE;
        ai_captain_observe_hit(m, r, field, hard);

        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.location = (Vector3D){0.0f, BAT_CONTACT_HEIGHT, 0.0f};
        launch_batted_ball(&m->ball, batted_ball_velocity(-0.35f, 0.14f, 0.72f), FIELDERS_REACTION_TICKS);
        ai_captain_observe_hit(m, r, field, hard);
    }
    ASSERT_EQ(
        FORMATION_SHIFT_LEFT, ai_captain_choose_formation(hard), "Hard captain counter-shifts left against pull habit"
    );

    // Hands emit INTENT_SET_FORMATION with the captain's shift when not pitching.
    m->ball.pitch_in_flight = 0;
    m->catching_action.kind = CATCHING_ACTION_NONE;
    m->fielding_posts.formation = FORMATION_AUTO;
    const AICatchingPlan shift_plan = ai_captain_plan_catching(m, r, hard, false);
    IntentChannel ch = {0};
    update_catching_ai(m, r, field, &shift_plan, hard, &ch);
    bool sent_shift = false;
    for (int i = 0; i < ch.count; i++) {
        if (ch.message[i].kind == INTENT_SET_FORMATION &&
            ch.message[i].as.set_formation.formation == FORMATION_SHIFT_LEFT) {
            sent_shift = true;
        }
    }
    ASSERT(sent_shift, "catching hands declare the captain's counter-shift via INTENT_SET_FORMATION");

    // Opponent adapts and starts hitting right: memory decays and shifts to the right side.
    for (int k = 0; k < 12; k++) {
        r->between_pitch.bat_outcome = BAT_OUTCOME_NONE;
        ai_captain_observe_hit(m, r, field, hard);

        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.location = (Vector3D){0.0f, BAT_CONTACT_HEIGHT, 0.0f};
        launch_batted_ball(&m->ball, batted_ball_velocity(0.35f, 0.14f, 0.72f), FIELDERS_REACTION_TICKS);
        ai_captain_observe_hit(m, r, field, hard);
    }
    ASSERT_EQ(
        FORMATION_SHIFT_RIGHT, ai_captain_choose_formation(hard), "decaying memory follows when the batter adapts"
    );

    // Easy captain (tactics/memory off) stays in FORMATION_AUTO even against the same habit.
    AIMind* easy = &ai.minds[0];
    easy->dials = ai_dials_for_level(AI_LEVEL_EASY);
    for (int k = 0; k < 6; k++) {
        r->between_pitch.bat_outcome = BAT_OUTCOME_NONE;
        ai_captain_observe_hit(m, r, field, easy);
        r->between_pitch.bat_outcome = BAT_OUTCOME_HIT;
        m->ball.location = (Vector3D){0.0f, BAT_CONTACT_HEIGHT, 0.0f};
        launch_batted_ball(&m->ball, batted_ball_velocity(-0.35f, 0.14f, 0.72f), FIELDERS_REACTION_TICKS);
        ai_captain_observe_hit(m, r, field, easy);
    }
    ASSERT_EQ(FORMATION_AUTO, ai_captain_choose_formation(easy), "Easy captain holds basic FORMATION_AUTO");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 6: throw ahead of a runner actively running forward, not on a retreat or lead.
// On strike 1/2 a batter running toward 1st still holds home, so back < ball_to_1st < forward in the
// first half of the leg. The fielder still throws to 1st (not home) while he runs forward, and holds
// off once he turns back toward home.
int test_position_throw_ahead_of_forward_runner(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    place_runner_at_base(ctx, 0, BASE_HOME, 0.2f);
    initialize_referee_from_physical_state(ctx);
    r->referee.batting_players[0].current_safety_base = BASE_HOME;
    m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[0].path.going_forward = 1;

    const float back = runner_ticks_back(m, field, 0);
    const float fwd = runner_ticks_forward(m, field, 0);
    ASSERT(back + 20.0f < fwd, "runner is still in the first half of the leg to 1st");

    BallClock clock = ball_at_every_base_after(1000.0f);
    clock.to[BASE_FIRST].ticks = 0.5f * (back + fwd); // slower than retreat, faster than reaching 1st
    ASSERT_EQ(
        BASE_FIRST, judge_best_burn(m, r, field, &clock, false),
        "throw to 1st when batter is actively running forward toward 1st"
    );

    m->players[0].path.going_forward = 0;
    ASSERT_EQ(
        BASE_NONE, judge_best_burn(m, r, field, &clock, false),
        "do not waste a throw to 1st once batter is already retreating back to home"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Easy's throw_delay_ticks holds a brief, human-like decision beat after catching before firing
// a throw, without slowing any body or throw speed once released.
int test_catching_ai_throw_delay_pauses_before_throwing(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    place_runner_at_base(ctx, 0, BASE_HOME, 0.25f);
    initialize_referee_from_physical_state(ctx);
    m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[0].path.going_forward = 1;

    const int fielder = m->fielding_posts.baseman[BASE_FIRST];
    m->players[fielder].body.location = (Vector3D){-4.0f, 0.0f, -14.0f};
    m->ball.holder = fielder;
    m->ball.location = m->players[fielder].body.location;
    m->catching_action.kind = CATCHING_ACTION_NONE;
    // Place a second fielder guarding 1st base so the throw has a ready receiver.
    const int cover = m->fielding_posts.baseman[BASE_SECOND];
    m->players[cover].body.location = field->first_base_post;

    AIControllerState ai;
    init_ai_controller(&ai, 19u);
    AIMind* easy = &ai.minds[1];
    easy->dials = ai_dials_for_level(AI_LEVEL_EASY);
    easy->dials.throw_delay_ticks = 6;
    const AICatchingPlan plan = {.formation = FORMATION_AUTO, .pitch_power = 0.4f, .pickoff_leads = 0};

    for (int t = 0; t < 6; t++) {
        IntentChannel ch = {0};
        update_catching_ai(m, r, field, &plan, easy, &ch);
        for (int i = 0; i < ch.count; i++) {
            ASSERT(ch.message[i].kind != INTENT_THROW_TARGET, "must wait during throw_delay_ticks");
        }
    }

    IntentChannel ch = {0};
    update_catching_ai(m, r, field, &plan, easy, &ch);
    bool threw = false;
    for (int i = 0; i < ch.count; i++) {
        if (ch.message[i].kind == INTENT_THROW_TARGET) threw = true;
    }
    ASSERT(threw, "fires throw cleanly once throw_delay_ticks has elapsed");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// §14 judge alignment: runner_ticks_forward and runner_ticks_back must agree with actual body_step
// touch arrival ticks (within <= 1.5 ticks) across all 4 forward legs and retreats.
int test_runner_ticks_agree_with_section_14_touch_arrival(void)
{
    const BaseID legs[4] = {BASE_HOME, BASE_FIRST, BASE_SECOND, BASE_THIRD};
    for (int k = 0; k < 4; k++) {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        PlayerInfo* p = &m->players[0];
        const Vector3D start =
            (legs[k] == BASE_HOME) ? (Vector3D){0.0f, 0.0f, 1.0f} : field_base_run_point(field, legs[k]);

        p->batting.presence =
            (BattingPresence){legs[k] == BASE_HOME ? PLAYER_STATE_AT_BAT : PLAYER_STATE_ON_BASE, legs[k]};
        p->body.location = start;
        p->body.previous_location = start;
        p->body.velocity = (Vector3D){0};
        p->motion = (PlayerMotion){0};
        p->path.waypoint = 0;

        const float predicted = runner_ticks_forward(m, field, 0);
        run_to_next_base(m, field, 0, legs[k]);
        int actual = 0;
        for (int t = 1; t <= 1000; t++) {
            player_location_orientation_and_targets(m, field);
            if (p->path.arrived_at_base) {
                actual = t;
                break;
            }
            base_runner_movements_on_base_arrivals(m);
        }
        ASSERT(actual > 0, "runner reached next base");
        ASSERT(fabsf((float)actual - predicted) <= 1.5f, "runner_ticks_forward matches §14 touch arrival ticks");
        cleanup_scenario(ctx);
    }

    // Retreats from mid-leg back to BASE_FIRST, BASE_SECOND, BASE_THIRD (before flag), and BASE_HOME.
    for (int k = 0; k < 4; k++) {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        const FieldPositions* field = ctx->state->field_positions;
        PlayerInfo* p = &m->players[0];
        place_runner_at_base(ctx, 0, legs[k], 0.35f);
        p->batting.presence.state = PLAYER_STATE_RUNNING;
        p->body.velocity = (Vector3D){0};
        p->motion = (PlayerMotion){0};
        p->path.waypoint = 0;

        const float predicted = runner_ticks_back(m, field, 0);
        run_to_previous_base(m, field, 0, legs[k]);
        int actual = 0;
        for (int t = 1; t <= 1000; t++) {
            player_location_orientation_and_targets(m, field);
            if (p->batting.presence.state == PLAYER_STATE_ON_BASE || p->batting.presence.state == PLAYER_STATE_AT_BAT) {
                actual = t;
                break;
            }
        }
        ASSERT(actual > 0, "retreating runner touched base");
        ASSERT(fabsf((float)actual - predicted) <= 1.5f, "runner_ticks_back matches §14 retreat touch ticks");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// Named position 7: between-pitch pickoff reaction in batting_ai.c.
// With bat_outcome == BAT_OUTCOME_NONE:
//   1. Ball resting calmly at home -> leading runner holds his quiet lead (no spurious RETURN).
//   2. Pitcher winding up or throwing a pickoff to 1st -> batting AI immediately recalls leading
//      runner via RUNNER_ORDER_RETURN.
//   3. Wild / loose ball far in the outfield -> batting AI sends runner forward via RUNNER_ORDER_NOW.
int test_position_batting_ai_reacts_to_between_pitch_pickoff(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    setup_pitcher_ready(ctx);

    const int first_man = m->fielding_posts.baseman[BASE_FIRST];
    m->players[first_man].body.location = field->first_base_post;

    initialize_referee_from_physical_state(ctx);
    const Vector3D lead_pos = runner_lead_point(field, BASE_FIRST, FIRST_BASE_LEAD_METRES);
    m->players[ON_FIRST].body.location = lead_pos;
    m->players[ON_FIRST].body.previous_location = lead_pos;
    m->players[ON_FIRST].batting.presence.state = PLAYER_STATE_LEADING;
    m->players[ON_FIRST].path.lead_metres = FIRST_BASE_LEAD_METRES;
    r->between_pitch.bat_outcome = BAT_OUTCOME_NONE;
    r->half_inning.strikes = 1;

    AIControllerState ai;
    init_ai_controller(&ai, 77u);
    const AIBattingPlan plan = {.gather_react_ticks = 15};

    // 1. Quiet ball at home: leading runner is NOT recalled.
    {
        IntentChannel ch = {0};
        update_batting_ai(m, r, field, &plan, &ai.minds[0], &ch);
        int saw_return = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_FIRST &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_RETURN) {
                saw_return = 1;
            }
        }
        ASSERT_EQ(0, saw_return, "quiet ball resting at home must not recall a standing pre-pitch lead");
    }

    // 2a. Pitcher begins throwing a pickoff to 1st, but either before gather_react_ticks or while facing
    //     2nd (fake-aim): runner on 1st does NOT prematurely retreat (never peeks at catching_action.as.throw.target).
    {
        const int pitcher = m->fielding_posts.baseman[BASE_HOME];
        m->catching_action = (CatchingAction){
            .kind = CATCHING_ACTION_THROWING,
            .timer = 20,
            .as.throw = {.target = BASE_FIRST, .power = 0.8f, .powered = 1},
        };
        m->players[pitcher].body.orientation = (Vector3D){
            field->second_base.x - m->players[pitcher].body.location.x,
            0.0f,
            field->second_base.z - m->players[pitcher].body.location.z,
        };
        IntentChannel ch = {0};
        update_batting_ai(m, r, field, &plan, &ai.minds[0], &ch);
        int saw_return = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_FIRST &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_RETURN) {
                saw_return = 1;
            }
        }
        ASSERT_EQ(0, saw_return, "thrower facing 2nd does not trigger 1st-base gather retreat");

        // Facing 1st, but still before gather_react_ticks: waits for human-like reaction beat.
        m->players[pitcher].body.orientation = (Vector3D){
            field->first_base.x - m->players[pitcher].body.location.x,
            0.0f,
            field->first_base.z - m->players[pitcher].body.location.z,
        };
        m->catching_action.timer = 10;
        ch = (IntentChannel){0};
        update_batting_ai(m, r, field, &plan, &ai.minds[0], &ch);
        saw_return = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_FIRST &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_RETURN) {
                saw_return = 1;
            }
        }
        ASSERT_EQ(0, saw_return, "gather retreat waits for gather_react_ticks");

        // 2b. Facing 1st past gather_react_ticks: batting AI immediately recalls leading runner!
        m->catching_action.timer = 15;
        ch = (IntentChannel){0};
        update_batting_ai(m, r, field, &plan, &ai.minds[0], &ch);
        saw_return = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_FIRST &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_RETURN) {
                saw_return = 1;
            }
        }
        ASSERT_EQ(1, saw_return, "batting AI recalls leading runner once thrower faces 1st past gather_react_ticks");
    }

    // 3. Pickoff throw released into flight toward 1st: runner still retreats!
    {
        m->catching_action = (CatchingAction){0};
        scenario_throw_ball_to_base(ctx, field->pitcher, BASE_FIRST);
        IntentChannel ch = {0};
        update_batting_ai(m, r, field, &plan, &ai.minds[0], &ch);
        int saw_return = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_FIRST &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_RETURN) {
                saw_return = 1;
            }
        }
        ASSERT_EQ(1, saw_return, "batting AI recalls leading runner while pickoff throw is in flight");
    }

    // 4. Wild throw bouncing far in deep outfield (bat_outcome == BAT_OUTCOME_NONE): runner advances to 2nd!
    {
        m->ball.holder = -1;
        m->ball.location = (Vector3D){0.0f, 0.2f, -85.0f};
        m->ball.velocity = (Vector3D){0.0f, 0.0f, -0.05f};
        m->ball.moving = 1;
        m->ball.on_ground = 1;
        m->ball.flight_has_hit_ground = 1;
        m->ball.thrown_to = BASE_NONE;
        IntentChannel ch = {0};
        update_batting_ai(m, r, field, &plan, &ai.minds[0], &ch);
        int saw_now = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_FIRST &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_NOW) {
                saw_now = 1;
            }
        }
        ASSERT_EQ(1, saw_now, "batting AI sends leading runner forward on a wild between-pitch throw");
    }

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 8: close pesäkilpa throw margin and honest pickoff envelope in judge_best_burn.
//   - When no sure burn exists, an actively running runner beating the throw by <= 12 ticks (0.24 s)
//     still draws a throw instead of meekly throwing home.
//   - A sure burn always outranks a close-race challenge, and a hopeless race (> 12 ticks late) is skipped.
//   - Pickoff envelope: calm baseline lead is ignored; greedy dare lead is attacked; §22 delay_warned
//     suppresses speculative pickoffs.
int test_position_close_pesakilpa_throw_margin_and_pickoff_envelope(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    // 1. Close pesäkilpa challenge vs hopeless race vs sure burn priority.
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.5f);
    initialize_referee_from_physical_state(ctx);
    m->players[ON_FIRST].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[ON_FIRST].path.going_forward = 1;

    const float fwd = runner_ticks_forward(m, field, ON_FIRST);
    BallClock clock = ball_at_every_base_after(1000.0f);
    clock.to[BASE_SECOND].ticks = fwd + 8.0f; // runner beats throw by 8 ticks (0.16 s)
    ASSERT_EQ(
        BASE_SECOND, judge_best_burn(m, r, field, &clock, false),
        "challenges close pesäkilpa race within margin instead of giving up"
    );

    clock.to[BASE_SECOND].ticks = fwd + 25.0f; // hopeless 0.50 s late
    ASSERT_EQ(BASE_NONE, judge_best_burn(m, r, field, &clock, false), "does not waste throw on hopeless race");

    // Add a sure burn on 3rd -> home: sure burn must always beat a close challenge at 2nd.
    place_runner_at_base(ctx, 3, BASE_THIRD, 0.4f);
    m->players[3].batting.presence.state = PLAYER_STATE_RUNNING;
    m->players[3].path.going_forward = 1;
    r->referee.batting_players[3].current_safety_base = BASE_THIRD;
    clock.to[BASE_SECOND].ticks = fwd + 6.0f;
    clock.to[BASE_HOME].ticks = runner_ticks_forward(m, field, 3) - 5.0f;
    ASSERT_EQ(BASE_HOME, judge_best_burn(m, r, field, &clock, false), "sure burn always beats close-race challenge");
    cleanup_scenario(ctx);

    // 2. Honest pickoff envelope from home -> 1st.
    ctx = create_scenario();
    m = ctx->state->match;
    r = ctx->state->rules;
    field = ctx->state->field_positions;
    setup_batter_at_home(ctx, 0);
    place_runner_at_base(ctx, ON_FIRST, BASE_FIRST, 0.0f);
    setup_pitcher_ready(ctx);
    const int first_man = m->fielding_posts.baseman[BASE_FIRST];
    m->players[first_man].body.location = field->first_base_post;
    initialize_referee_from_physical_state(ctx);

    // Safe modest standing lead (0.75 m): body instinct beats the throw -> judge skips pointless pickoff.
    const Vector3D base_pos = runner_lead_point(field, BASE_FIRST, 0.75f);
    m->players[ON_FIRST].body.location = base_pos;
    m->players[ON_FIRST].batting.presence.state = PLAYER_STATE_LEADING;
    BallClock pick_clk = read_ball_clock(m, field);
    ASSERT_EQ(
        BASE_NONE, judge_best_burn(m, r, field, &pick_clk, true),
        "judge ignores safe modest 0.75 m lead that beats 0.20 s body-instinct pickoff"
    );

    // Greedy dare lead (3.5 m): throw beats 0.20 s body instinct -> judge fires pickoff to 1st!
    const Vector3D dare_pos = runner_lead_point(field, BASE_FIRST, 3.5f);
    m->players[ON_FIRST].body.location = dare_pos;
    pick_clk = read_ball_clock(m, field);
    ASSERT_EQ(
        BASE_FIRST, judge_best_burn(m, r, field, &pick_clk, true),
        "judge attacks greedy 3.5 m dare lead past the 0.20 s body-instinct envelope"
    );

    // Under §22 delay_warned, skip speculative pickoff (3.5 m is beat-able by gather read, so ball_from > back).
    r->half_inning.delay_warned = 1;
    ASSERT_EQ(
        BASE_NONE, judge_best_burn(m, r, field, &pick_clk, true),
        "§22 delay_warned suppresses speculative pickoff so AI avoids giving away free walks"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

// Named position 9: post-apex imperfect pitch reading (never tick-1 exact landing solve) and
// batter pitch-height + väärä-rate observation memory.
int test_position_batting_ai_reads_pitch_post_apex_and_adapts_pitch_memory(void)
{
    // Part A: A rising tactical väärä is NOT judged on tick 1; once descending past apex (vy < -0.04),
    // the batter calls it wrong, withdraws the swing, and recalls a forward-running 3rd-base runner.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* field = ctx->state->field_positions;

        setup_batter_at_home(ctx, 1);
        place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
        setup_pitcher_ready(ctx);
        initialize_referee_from_physical_state(ctx);
        m->players[0].batting.presence.state = PLAYER_STATE_RUNNING;
        m->players[0].path.going_forward = 1;

        AIControllerState ai;
        init_ai_controller(&ai, 101u);
        AIMind* mind = &ai.minds[0];
        mind->dials = ai_dials_for_level(AI_LEVEL_HARD);
        mind->swing = (AISwingPlan){.decided = 1, .power = 0.7f, .loft = 0.2f};
        const AIBattingPlan plan = ai_captain_plan_batting(m, r, mind);

        // Launch a tactical väärä (+x toward lukkari): rising on tick 1 (vy > 0).
        launch_pitched_ball(&m->ball, pitch_velocity_from_aim(0.08f, 0.26f), m->fielding_posts.baseman[BASE_HOME]);
        IntentChannel ch = {0};
        update_batting_ai(m, r, field, &plan, mind, &ch);
        ASSERT_EQ(0, mind->swing.pitch_judged, "batting AI must NOT judge a rising pitch on tick 1");
        ASSERT_EQ(0, mind->swing.wrong_pitch, "rising pitch is not yet called wrong");

        // Advance the ball until it is falling past apex (vy < -0.04).
        for (int t = 0; t < 120 && m->ball.velocity.y >= -0.04f; t++) {
            ball_step(&m->ball, NULL, false);
        }
        ch = (IntentChannel){0};
        update_batting_ai(m, r, field, &plan, mind, &ch);
        ASSERT_EQ(1, mind->swing.pitch_judged, "post-apex descending pitch is judged");
        ASSERT_EQ(1, mind->swing.wrong_pitch, "wide tactical väärä is called wrong post-apex");
        int saw_pass = 0;
        int saw_recall = 0;
        for (int i = 0; i < ch.count; i++) {
            if (ch.message[i].kind == INTENT_SWING_PASS) saw_pass = 1;
            if (ch.message[i].kind == INTENT_RUNNER_ORDER && ch.message[i].as.runner_order.base == BASE_THIRD &&
                ch.message[i].as.runner_order.order == RUNNER_ORDER_RETURN) {
                saw_recall = 1;
            }
        }
        ASSERT_EQ(1, saw_pass, "post-apex väärä withdraws the committed swing");
        ASSERT_EQ(1, saw_recall, "post-apex väärä recalls the forward-running 3rd-base runner");
        cleanup_scenario(ctx);
    }

    // Part B: Batter pitch-height memory adapts to repeated tolppas on Hard, and stays flat on Easy.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* field = ctx->state->field_positions;
        setup_batter_at_home(ctx, 1);
        setup_pitcher_ready(ctx);
        initialize_referee_from_physical_state(ctx);

        AIControllerState ai_hard, ai_easy;
        init_ai_controller(&ai_hard, 202u);
        init_ai_controller(&ai_easy, 202u);
        ai_hard.minds[0].dials = ai_dials_for_level(AI_LEVEL_HARD);
        ai_easy.minds[0].dials = ai_dials_for_level(AI_LEVEL_EASY);

        const int pitcher = m->fielding_posts.baseman[BASE_HOME];
        for (int p = 0; p < 6; p++) {
            m->ball.pitch_in_flight = 0;
            IntentChannel ch = {0};
            const AIBattingPlan ph = ai_captain_plan_batting(m, r, &ai_hard.minds[0]);
            const AIBattingPlan pe = ai_captain_plan_batting(m, r, &ai_easy.minds[0]);
            update_batting_ai(m, r, field, &ph, &ai_hard.minds[0], &ch);
            ch = (IntentChannel){0};
            update_batting_ai(m, r, field, &pe, &ai_easy.minds[0], &ch);

            launch_pitched_ball(&m->ball, pitch_velocity_from_aim(0.94f, 0.0f), pitcher);
            ch = (IntentChannel){0};
            update_batting_ai(m, r, field, &ph, &ai_hard.minds[0], &ch);
            ch = (IntentChannel){0};
            update_batting_ai(m, r, field, &pe, &ai_easy.minds[0], &ch);
        }
        ASSERT(ai_hard.minds[0].expected_pitch_power > 0.75f, "Hard batter adapts expected_pitch_power to tolppas");
        ASSERT_FLOAT_EQ(
            0.10f, ai_easy.minds[0].expected_pitch_power, 1e-4f, "Easy (memory_decay == 0) keeps default pitch memory"
        );
        cleanup_scenario(ctx);
    }

    // Part C: Batter balls==0 väärä-rate memory rises against repeated tactical vääräs with runners on base.
    {
        ScenarioContext* ctx = create_scenario();
        MatchSession* m = ctx->state->match;
        GameRulesState* r = ctx->state->rules;
        const FieldPositions* field = ctx->state->field_positions;
        setup_batter_at_home(ctx, 1);
        place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
        setup_pitcher_ready(ctx);
        initialize_referee_from_physical_state(ctx);

        AIControllerState ai;
        init_ai_controller(&ai, 303u);
        AIMind* mind = &ai.minds[0];
        mind->dials = ai_dials_for_level(AI_LEVEL_HARD);
        const int pitcher = m->fielding_posts.baseman[BASE_HOME];

        for (int p = 0; p < 6; p++) {
            r->half_inning.balls = 0;
            mind->swing = (AISwingPlan){.decided = 1, .power = 0.6f, .loft = 0.2f};
            launch_pitched_ball(&m->ball, pitch_velocity_from_aim(0.08f, 0.26f), pitcher);
            for (int t = 0; t < 120 && m->ball.velocity.y >= -0.04f; t++) {
                ball_step(&m->ball, NULL, false);
            }
            const AIBattingPlan plan = ai_captain_plan_batting(m, r, mind);
            IntentChannel ch = {0};
            update_batting_ai(m, r, field, &plan, mind, &ch);
        }
        ASSERT(mind->expected_vaara_rate > 0.75f, "Hard batter learns high opponent balls==0 väärä rate");
        cleanup_scenario(ctx);
    }

    return TEST_PASSED;
}

// Named position 10: pitching captain's three rules (empty-field height by batter speed, tactical
// väärä only on balls == 0 scaled by observed leave rate, low workhorse otherwise) and physical
// runner-break observation.
int test_position_pitching_captain_three_rules_and_leave_memory(void)
{
    ScenarioContext* ctx = create_scenario();
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;
    const FieldPositions* field = ctx->state->field_positions;

    setup_batter_at_home(ctx, 0);
    setup_pitcher_ready(ctx);
    initialize_referee_from_physical_state(ctx);

    AIControllerState ai;
    init_ai_controller(&ai, 404u);
    AIMind* cap = &ai.minds[1];
    cap->dials = ai_dials_for_level(AI_LEVEL_HARD);

    // Part A: Empty-field pitch height craft adapts to batter speed (tolppa vs slow, half-high vs fast).
    r->half_inning.balls = 0;
    m->players[0].attributes.speed = 1;
    int slow_tolppas = 0;
    for (int i = 0; i < 200; i++) {
        const AICatchingPlan p = ai_captain_plan_catching(m, r, cap, true);
        if (p.pitch_power >= 0.80f) slow_tolppas++;
        ASSERT_FLOAT_EQ(0.0f, p.pitch_direction, 1e-4f, "no tactical väärä on empty field");
    }
    ASSERT(slow_tolppas > 80, "slow empty-field batter draws frequent full tolppas");

    m->players[0].attributes.speed = 5;
    int fast_tolppas = 0;
    int fast_half_high = 0;
    for (int i = 0; i < 200; i++) {
        const AICatchingPlan p = ai_captain_plan_catching(m, r, cap, true);
        if (p.pitch_power >= 0.80f) fast_tolppas++;
        if (p.pitch_power >= 0.35f && p.pitch_power <= 0.50f) fast_half_high++;
    }
    ASSERT_EQ(0, fast_tolppas, "fast empty-field batter never receives free-steal full tolppas");
    ASSERT(fast_half_high > 50, "fast empty-field batter receives half-high puolikorkea mix");

    // Part B: With runner on 3rd, tactical väärä scales with observed leave rate and stops on balls >= 1.
    place_runner_at_base(ctx, 1, BASE_THIRD, 0.0f);
    initialize_referee_from_physical_state(ctx);
    r->half_inning.balls = 0;

    cap->expected_leave_rate = 0.90f;
    int agg_wrongs = 0;
    for (int i = 0; i < 200; i++) {
        const AICatchingPlan p = ai_captain_plan_catching(m, r, cap, true);
        if (p.pitch_direction > 0.20f) agg_wrongs++;
    }
    cap->expected_leave_rate = 0.05f;
    int timid_wrongs = 0;
    for (int i = 0; i < 200; i++) {
        const AICatchingPlan p = ai_captain_plan_catching(m, r, cap, true);
        if (p.pitch_direction > 0.20f) timid_wrongs++;
    }
    ASSERT(agg_wrongs > 60, "aggressive balls==0 runner draws frequent tactical väärä");
    ASSERT(timid_wrongs < 20, "timid balls==0 runner rarely draws wasted tactical väärä");

    r->half_inning.balls = 1; // väärä alla
    cap->expected_leave_rate = 1.0f;
    for (int i = 0; i < 100; i++) {
        const AICatchingPlan p = ai_captain_plan_catching(m, r, cap, true);
        ASSERT_FLOAT_EQ(0.0f, p.pitch_direction, 1e-4f, "no tactical väärä when balls >= 1 (väärä alla)");
    }

    // Part C: Physical runner-break observation moves expected_leave_rate up and down cleanly.
    r->half_inning.balls = 0;
    cap->expected_leave_rate = 0.50f;
    for (int k = 0; k < 6; k++) {
        m->ball.pitch_in_flight = 0;
        ai_captain_observe_hit(m, r, field, cap);
        m->ball.pitch_in_flight = 1;
        m->players[1].batting.presence.state = PLAYER_STATE_RUNNING;
        m->players[1].path.going_forward = 1;
        ai_captain_observe_hit(m, r, field, cap);
    }
    ASSERT(cap->expected_leave_rate > 0.85f, "repeated balls==0 breaks raise expected_leave_rate");

    for (int k = 0; k < 6; k++) {
        m->ball.pitch_in_flight = 0;
        ai_captain_observe_hit(m, r, field, cap);
        m->ball.pitch_in_flight = 1;
        m->players[1].batting.presence.state = PLAYER_STATE_ON_BASE;
        m->players[1].path.going_forward = 0;
        ai_captain_observe_hit(m, r, field, cap);
    }
    ASSERT(cap->expected_leave_rate < 0.25f, "repeated balls==0 stays lower expected_leave_rate");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
