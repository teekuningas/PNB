#include "ai/catching_ai.h"
#include <math.h>
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"
#include "intent_channel.h"
#include "actions/throwing_system.h"
#include "actions/batting_system.h"
#include "ai/play_judge.h"
#include "fielding.h"
#include "pitching_ai_strategy.h"
#include "rng.h"
#include "base_logic.h"
#include "base_control.h"

// How long (frames) after the batter is ready the AI waits before pitching — a deliberate pause so a
// human batter can settle, and so the fielders can get home. (Was the legacy batterReadyTimer>70 gate +
// the pitchTime>=100 ramp, collapsed into one clock.)
#define AI_PITCH_DELAY 150

static void update_ai_pitching(
    const MatchSession* match, const FieldPositions* fieldPositions, const RefereeState* referee,
    const HalfInningState* halfInningState, AIControllerState* aiController, IntentChannel* channel
)
{
    int pitcherIndex = match->fielding_posts.baseman[0];
    const int playStopped =
        (referee->foul_state != FOUL_STATE_NONE || referee->end_of_inning_state != END_INNING_STATE_NONE ||
         referee->next_pair_state != HR_PAIR_STATE_NONE);

    // Try to pitch when: the pitcher holds the ball at home, play is not stopped for a pending
    // reset, §24 pitch rights are granted, no catching action is in progress, no pitch is already
    // going, the batter has had a moment to settle, and the fielders are in their formation. The AI
    // then DECLARES the pitch's two values directly — no meter to puppeteer, no lock machine to mirror.
    if (!playStopped && pitcherIndex != -1 && match->ball.holder == pitcherIndex &&
        fielder_in_formation(match, fieldPositions, pitcherIndex) &&
        halfInningState->pitch_rights == PITCH_RIGHTS_GRANTED && match->catching_action.kind == CATCHING_ACTION_NONE &&
        !match->ball.pitch_in_flight && aiController->batter_ready_timer > AI_PITCH_DELAY) {

        const int catch_team = (match->batting_team + 1) % 2;
        const int catch_begin = team_player_begin(catch_team);
        const int catch_end = team_player_end(catch_team);
        int fielders_home = 1;
        for (int i = catch_begin; i < catch_end; i++) {
            if (player_is_fielding(match, i) && !fielder_in_formation(match, fieldPositions, i)) {
                fielders_home = 0;
            }
        }

        if (fielders_home) {
            int rand_power = seeded_rand(&aiController->rng_seed, 5);
            int rand_dir = seeded_rand(&aiController->rng_seed, 7);
            int rand_choice = seeded_rand(&aiController->rng_seed, 10);
            PitchAim aim = decide_pitch_aim(
                count_active_batting_players(match), halfInningState->strikes, halfInningState->balls, rand_power,
                rand_dir, rand_choice
            );
            // Both values at once, in the same tick: the power begins the windup and the aim is held on
            // it. The staggered reveal the batter reacts to is real — the windup's length scales with the
            // toss, so a batter loading during the crouch is reading this decision physically.
            intent_push(channel, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {.power = aim.power}});
            intent_push(
                channel, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {.direction = aim.direction}}
            );
        }
    }

    // batter_ready_timer: the AI's pre-pitch pause clock (counts up while the pitcher holds the ball
    // with pitch rights granted and a ready batter; reset otherwise — including during a pickoff
    // throw — so a batter never gets quick-pitched on the frame the return throw lands).
    const int canSettle = !playStopped && pitcherIndex != -1 && match->ball.holder == pitcherIndex &&
                          batter_stands_ready(&match->at_bat) && halfInningState->pitch_rights == PITCH_RIGHTS_GRANTED;
    if (canSettle && aiController->batter_ready_timer == -1) {
        aiController->batter_ready_timer = 0;
    } else if (!canSettle) {
        aiController->batter_ready_timer = -1;
    }
    if (aiController->batter_ready_timer != -1) {
        aiController->batter_ready_timer++;
    }
}

static void run_with_the_ball(IntentChannel* channel, Vector3D point)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_MOVE_TARGET, .as.move_target.point = point});
}

static void throw_to(IntentChannel* channel, BaseID base, float power)
{
    intent_push(channel, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = base}});
    intent_push(channel, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = power}});
}

// The burn to go for: the most valuable runner the ball can beat to the next base, before he is safe there or back
// where he came from. BASE_NONE when nobody can be had.
static BaseID best_burn(const MatchSession* match, const FieldPositions* field, const BallClock* clock)
{
    BaseID best = BASE_NONE;
    float best_worth = 0.0f;
    const int begin = team_player_begin(match->batting_team);
    for (int i = begin; i < begin + ROSTER_SIZE; i++) {
        const BattingPresence* at = &match->players[i].batting.presence;
        if (at->state != PLAYER_STATE_RUNNING && at->state != PLAYER_STATE_LEADING) continue;
        if (!base_can_advance(at->base_id) && at->base_id != BASE_THIRD) continue;
        const BaseID next = (at->base_id == BASE_THIRD) ? BASE_HOME : base_get_next(at->base_id);
        const float safe_in = fminf(runner_ticks_forward(match, field, i), runner_ticks_back(match, field, i));
        const float worth = value_at_base(base_get_next(at->base_id));
        if (clock->to[next].ticks < safe_in && worth > best_worth) {
            best_worth = worth;
            best = next;
        }
    }
    return best;
}

// Where the ball belongs when nobody can be burnt: with the lukkari at home, by way of whichever field base can be
// reached soonest if the next pitch still needs one (§24).
static BaseID resting_place(const GameRulesState* rules, const BallClock* clock)
{
    const RefereeState* referee = &rules->referee;
    const bool needs_field_base = rules->half_inning.pitch_rights == PITCH_RIGHTS_NEED_FIELD_BASE &&
                                  referee->foul_state == FOUL_STATE_NONE &&
                                  referee->end_of_inning_state == END_INNING_STATE_NONE;
    if (!needs_field_base) return BASE_HOME;
    BaseID best = BASE_FIRST;
    for (int base = BASE_SECOND; base <= BASE_THIRD; base++) {
        if (clock->to[base].ticks < clock->to[best].ticks) best = (BaseID)base;
    }
    return best;
}

static void bring_ball_to(const MatchSession* match, const FieldPositions* field, BaseID base, IntentChannel* channel)
{
    const int holder = match->ball.holder;
    const Vector3D target = throw_target_point(field, base);
    const BallToBase way = ball_to_base(match, field, holder, match->players[holder].body.location, 0.0f, base);
    if (way.on_foot || way.receiver_ticks > way.throw_ticks) {
        run_with_the_ball(channel, target);
    } else {
        throw_to(channel, base, way.power);
    }
}

void update_catching_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions,
    AIControllerState* aiController, IntentChannel* channel
)
{
    update_ai_pitching(match, fieldPositions, &rules->referee, &rules->half_inning, aiController, channel);

    // The chase is the fielders' own instinct (fielding.c). What takes a decision is what to do with the ball.
    if (match->ball.holder == -1 || match->catching_action.kind != CATCHING_ACTION_NONE) return;
    const BallClock clock = read_ball_clock(match, fieldPositions);
    const BaseID burn = best_burn(match, fieldPositions, &clock);
    if (burn != BASE_NONE) {
        if (get_ball_at_base_index(match, fieldPositions) != (int)burn) {
            bring_ball_to(match, fieldPositions, burn, channel);
        }
        return;
    }
    const BaseID rest = resting_place(rules, &clock);
    const int lukkari = match->fielding_posts.baseman[BASE_HOME];
    if (rest == BASE_HOME && match->ball.holder == lukkari) {
        // He carries it to the plate, where the next pitch is given.
        run_with_the_ball(channel, fieldPositions->pitcher);
        return;
    }
    bring_ball_to(match, fieldPositions, rest, channel);
}
