#include <math.h>
#include "field.h"
#include "rules_state.h"
#include "game_record.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"
#include <stdlib.h>

#include "ai/batting_ai.h"
#include "batting_ai_strategy.h"
#include "intent_channel.h"
#include "actions/batting_system.h"
#include "actions/pitching_system.h" // pitch_is_being_delivered — the plan lives exactly as long as the pitch
#include "rng.h"
#include "base_logic.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"

// The batting controller's one-line way of saying "this base, this command". Every run this AI
// declares goes through here, so the message shape is written once rather than at five call sites.
static void declare_run(IntentChannel* channel, BaseID base, RunIntent command)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_BASE_RUN, .as.base_run = {.base = base, .command = command}});
}

// How crowded the bases are, in the three grades the batting strategy distinguishes.
static AIFieldOccupancy field_status(const MatchSession* match, const RefereeState* referee)
{
    if (get_base_controller(match, referee, BASE_FIRST) != -1) return AI_FIELD_FIRST_OCCUPIED;
    if (get_base_controller(match, referee, BASE_SECOND) != -1 ||
        get_base_controller(match, referee, BASE_THIRD) != -1) {
        return AI_FIELD_SCORING;
    }
    return AI_FIELD_EMPTY;
}

// The batting strategy for the situation as it stands. It is a pure function of durable world state
// and draws nothing random, so it is asked afresh wherever it is needed instead of being remembered:
// a remembered copy is a second thing to keep true, and keeping it true is what once had the engine
// reaching into this controller to clear a "plan calculated" bit after every reset.
static BattingStrategy batting_strategy_now(const MatchSession* match, const GameRulesState* rules)
{
    int batterIndex = get_active_batter_index(match);
    int power = (batterIndex != -1) ? match->players[batterIndex].attributes.power : 0;
    int speed = (batterIndex != -1) ? match->players[batterIndex].attributes.speed : 0;
    return calculate_batting_strategy(
        &rules->half_inning, field_status(match, &rules->referee), power, speed, rules->scoreboard.period
    );
}

// §27 gives the list, the strategy picks from it, and the pick is declared as a value. What used to be
// here was a walk: evaluate whoever the engine was showing, and if unhappy, push it along one and look
// again — deliberation carried out IN the world, two frames per step through a pair of click-simulation
// locks, guarded by a cycle detector that a skipped joker slot could slip past (bug #5) and a counter to
// catch it when it did. None of that has anything to say now: there is no cursor to walk and no loop to
// bound.
//
// Restated every frame the decision is open rather than sent once. It costs nothing to repeat — the
// value means the same thing however often it arrives — and it means the AI never has to know that the
// seat is not free until the previous batter has lost home.
static void declare_batter_choice(const MatchSession* match, const GameRulesState* rules, IntentChannel* channel)
{
    int candidates[BATTER_CANDIDATE_MAX];
    const int count = list_batter_candidates(match, &rules->scoreboard, &rules->half_inning, candidates);
    if (count == 0) return;

    const int bat_base = team_player_begin(match->batting_team);
    BatterCandidate scored[BATTER_CANDIDATE_MAX];
    for (int c = 0; c < count; c++) {
        const int pid = bat_base + candidates[c];
        scored[c].index = candidates[c];
        scored[c].power = match->players[pid].attributes.power;
        scored[c].speed = match->players[pid].attributes.speed;
    }

    const int choice = choose_batter(scored, count, field_status(match, &rules->referee));
    if (choice != -1) {
        intent_push(channel, (IntentMessage){.kind = INTENT_SELECT_BATTER, .as.select_batter = {.index = choice}});
    }
}

// Before the pitch, with the ball home: arm whoever the strategy sends. Both are self-limiting without
// reading runner_commitments.armed back from the engine: for 1st/2nd, RUN_FORWARD immediately transitions
// the runner to LEADING so the ON_BASE check stops re-sending on the next frame; for home and 3rd,
// actualize.c guards on armed[base] == 0 so restating RUN_FORWARD while settled is a repeat-safe no-op.
static void arm_runners_for_the_pitch(const MatchSession* match, const GameRulesState* rules, IntentChannel* channel)
{
    const BattingStrategy strategy = batting_strategy_now(match, rules);
    if (strategy.run_batter == 1) {
        declare_run(channel, BASE_HOME, RUN_FORWARD);
    }
    if (strategy.run_base_runners == 1) {
        for (int i = 1; i < BASE_COUNT; i++) {
            int index = get_base_controller(match, &rules->referee, (BaseID)i);
            if (index != -1 && match->players[index].batting.presence.state == PLAYER_STATE_ON_BASE) {
                declare_run(channel, (BaseID)i, RUN_FORWARD);
            }
        }
    }
}

// Before the pitch, with the ball away from home: pull any leading 1st/2nd runner back onto its base.
// RUN_BACK on a leading runner makes it run back; once it is no longer LEADING the command stops.
static void recall_leading_runners(const MatchSession* match, const GameRulesState* rules, IntentChannel* channel)
{
    if (batting_strategy_now(match, rules).run_base_runners != 1) return;
    for (int i = 1; i < 3; i++) {
        int index = get_base_controller(match, &rules->referee, (BaseID)i);
        if (index != -1 && match->players[index].batting.presence.state == PLAYER_STATE_LEADING) {
            declare_run(channel, (BaseID)i, RUN_BACK);
        }
    }
}

// The flight: judge the pitch, and restate the swing for as long as the ball is up.
//
// THE SWING is three complete values, decided once and restated for as long as the pitch lasts. What
// stood here was a click simulation: three copies of the same press-hold-release sequence, one per
// batting style, each timed against the engine's live meter and each sequenced by a lock. That meter
// read was the last one in the game, and the reason the engine had to keep a meter at all.
//
// Restating costs nothing and buys the property the whole design turns on: a value means the same thing
// however often it arrives, so a duplicate is a no-op and a message that goes missing is repaired by the
// next tick rather than by a retry.
static void
play_the_flight(const MatchSession* match, const GameRulesState* rules, AISwingPlan* plan, IntentChannel* channel)
{
    if (plan->wrong_pitch == 0 && is_wrong_pitch(
                                      match->ball.location.x, match->ball.location.y, match->ball.velocity.x,
                                      match->ball.velocity.y, GRAVITY, PLATE_WIDTH
                                  )) {
        plan->wrong_pitch = 1;
    }

    if (plan->wrong_pitch == 1) {
        // Väärä — and nobody can say so until the ball is in the air, which is exactly why the
        // withdrawal exists. Any runner who already broke for the next base is called back, since the
        // pitch is going to be a ball; RUN_BACK turns a forward run into a return, and once it is no
        // longer going forward the command stops.
        for (int i = 1; i < BASE_COUNT; i++) {
            int index = get_base_controller(match, &rules->referee, (BaseID)i);
            if (index != -1 && match->players[index].path.going_forward == 1) {
                declare_run(channel, (BaseID)i, RUN_BACK);
            }
        }
        // The power was committed during the windup; taking it back now is worth a ball, where
        // swinging and missing would be worth a strike. Whether there is a power to take back is the
        // plan's own memory — it was decided, and said, when the swing was open — never the engine's
        // copy of what this controller declared.
        if (plan->decided) {
            intent_push(channel, (IntentMessage){.kind = INTENT_SWING_PASS});
        }
    } else if (plan->decided == 1) {
        // The elevation is the flight's beat: where on the ball the bat meets it, which is a question
        // the batter answers while watching the pitch rather than before it exists.
        intent_push(
            channel, (IntentMessage){.kind = INTENT_SWING_VERTICAL, .as.swing_vertical = {.vertical = plan->vertical}}
        );
    }
}

// COMMIT THE POWER while the pitcher is still crouching — the batter's beat of the dance, and the AI
// takes it on the same terms a human does. What it may read here is the windup itself, which lengthens
// with the toss: the pitcher's decision made physical. It cannot read the pitch, because there is no
// ball yet, so committing is a real commitment — which is what gives a valesyöttö something to cost the
// batter. The whole swing is decided here, once per pitch, and the style it was decided as with it.
//
// Its own beat, deliberately, and not a rider on the pre-pitch arming. That is guarded on the ball being
// HOME, which stops holding the moment the windup lifts the ball onto the plate — so a power declared
// from inside it was declared for a frame or two and then never again, and eleven pitches in twelve went
// unswung at.
//
// "As early as it legally can", not "only during the windup". Normally that IS the windup — the crouch
// is long and the batter's cycle is open throughout it, which is the beat the dance wants. But a windup
// can begin while the previous swing is still following through, and a batter who insisted on the
// windup simply never committed on those pitches: a third of them went unswung at, and it read as a
// batting problem rather than a missed window.
static void commit_swing_power(
    const MatchSession* match, const GameRulesState* rules, AIControllerState* aiController, IntentChannel* channel
)
{
    AISwingPlan* plan = &aiController->swing;
    if (plan->decided == 0) {
        const AIBattingStyle style = batting_strategy_now(match, rules).style;
        // Two draws, written as two statements because their ORDER is part of the stream. As arguments
        // to one call they had no order in C at all: gcc evaluated them right to left, so the recorded
        // determinism baseline quietly depended on that compiler. This is the order gcc chose.
        const int randVertical = seeded_rand(&aiController->rng_seed, 201);
        const int randPower = seeded_rand(&aiController->rng_seed, 19);
        SwingDecision decision = decide_swing(style, randPower, randVertical);
        plan->style = (int)style;
        plan->power = decision.power;
        plan->vertical = decision.vertical;
        plan->angle = calculate_ai_batting_angle(style, seeded_rand(&aiController->rng_seed, 1000));
        plan->decided = 1;
    }
    intent_push(channel, (IntentMessage){.kind = INTENT_SWING_POWER, .as.swing_power = {.power = plan->power}});
    // Start walking to the chosen aim angle during the windup (just as a human strafes before release).
    intent_push(channel, (IntentMessage){.kind = INTENT_SWING_ANGLE, .as.swing_angle = {.angle = plan->angle}});
}

// Once a fair hit has bounced and is safely loose — either broken out of bounds (läpilyönti) or
// pierced deep into the fair outfield (should_advance_on_loose_ball) — send every eligible runner
// to the next base. Because this requires fair ground contact with no catch, it is koppi-safe.
//
// This is a deliberate "run now", so it declares RUN_COMMIT (the AI's equivalent of a human
// double-press), not RUN_FORWARD, which only arms. Once a runner is going_forward it is not re-issued, so
// there is no double-click simulation to sequence.
static void advance_runners_on_loose_hit(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions, IntentChannel* channel
)
{
    const BetweenPitchState* bps = &rules->between_pitch;
    if (!should_advance_on_loose_ball(
            bps->bat_outcome, bps->catch_has_been_made, rules->referee.foul_state, match->ball.thrown_to,
            match->ball.holder, match->ball.moving, bps->has_ball_hit_ground, match->ball.location.z,
            is_ball_out_of_bounds(&match->ball, fieldPositions)
        )) {
        return;
    }
    for (int i = 0; i < BASE_COUNT; i++) {
        int index = get_base_controller(match, &rules->referee, (BaseID)i);
        int shouldRun = 1;
        if (i == 0 && rules->half_inning.batter_may_leave_home == 0) continue;
        if (index == -1 || match->players[index].path.going_forward == 1) continue;
        // Tactically avoid sending a second runner into an interval another active runner is still
        // crossing (one throw to the next base would burn both under §33).
        const int bat_begin = team_player_begin(match->batting_team);
        const int bat_end = team_player_end(match->batting_team);
        for (int j = bat_begin; j < bat_end; j++) {
            BaseID bid = match->players[j].batting.presence.base_id;
            if (bid != BASE_NONE && base_to_int_index(bid) == i && j != index) {
                shouldRun = 0;
            }
        }
        if (shouldRun) {
            declare_run(channel, (BaseID)i, RUN_COMMIT);
        }
    }
}

// The batting controller, one tick: the dance's beats in the order they can arise. The first four are
// exclusive — the batter question, the two pre-pitch situations and the flight — and the rest are
// asked every tick.
void update_batting_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions,
    AIControllerState* aiController, IntentChannel* channel
)
{
    const int airborne = match->ball.pitch_in_flight;

    // Answer an open free-walk offer, restated for as long as it is offered: an answer that means the
    // same thing every time it arrives needs no edge and no memory.
    if (match->offers.free_walk == 1) {
        const Scoreboard* sb = &rules->scoreboard;
        const int batting_team = get_batting_team_index(sb);
        const int catching_team = (batting_team + 1) % 2;
        const int accept = should_accept_free_walk(
            sb->period, sb->inning, rules->homerun_contest.pair_index, sb->pair_count,
            game_record_current_runs(&rules->record, sb, batting_team),
            game_record_current_runs(&rules->record, sb, catching_team)
        );
        intent_push(channel, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = accept}});
    }

    // The batter is chosen only once the ball is home, so that in the normal situation the strategy has
    // more of the play's outcome to choose from. Base runners wait for §24 pitch rights before leading
    // off, since the lukkari must still throw to a field base until pitch rights are granted.
    const int ballHome = ball_is_home(match, fieldPositions);
    const int readyForPitch = ballHome && rules->half_inning.pitch_rights == PITCH_RIGHTS_GRANTED;
    if (match->offers.batter_seat == 1 && ballHome) {
        declare_batter_choice(match, rules, channel);
    } else if (batter_stands_ready(&match->at_bat) && !airborne && readyForPitch) {
        arm_runners_for_the_pitch(match, rules, channel);
    } else if (batter_stands_ready(&match->at_bat) && !airborne && !readyForPitch) {
        recall_leading_runners(match, rules, channel);
    } else if (airborne) {
        play_the_flight(match, rules, &aiController->swing, channel);
    }

    if (!aiController->swing.wrong_pitch && swing_may_be_declared(match)) {
        commit_swing_power(match, rules, aiController, channel);
    }

    // The plan belongs to one pitch, and a pitch spans the WINDUP as well as the flight — the power is
    // committed during the crouch and the elevation while the ball is up. So it is cleared when there is
    // no pitch at all, not merely when the ball is not in the air: an earlier reading wiped the plan on
    // the very frame it was made, and the elevation never arrived.
    //
    // "No pitch at all" is pitch_is_being_delivered — the windup or the flight — the same correction the
    // batter's window needed. Asked of the flight alone, back when its flag lied about windups, this cleared
    // the plan on EVERY frame of every windup after a half-inning's first — so the moment that window
    // opened, the controller re-decided its power, elevation and aim afresh each frame, burning three RNG
    // draws a frame and keeping only whatever the last one happened to be.
    //
    // The wrong-pitch judgement goes with it, being about the same pitch. Clearing it is this
    // controller's job alone: the engine used to clear it at release, which was the engine writing into a
    // controller's memory — and the one such write that was actually load-bearing.
    if (!pitch_is_being_delivered(match)) {
        aiController->swing = (AISwingPlan){0};
    }

    advance_runners_on_loose_hit(match, rules, fieldPositions, channel);
}
