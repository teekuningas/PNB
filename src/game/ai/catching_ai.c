#include "ai/catching_ai.h"
#include "field.h"
#include "rules_state.h"
#include "intents.h"
#include "world.h"
#include "ai/ai_memory.h"
#include "intent_channel.h"
#include "actions/throwing_system.h"
#include "actions/batting_system.h"
#include "catching_ai_strategy.h"
#include "pitching_ai_strategy.h"
#include "rng.h"
#include "base_logic.h"
#include "base_control.h"

// How long (frames) after the batter is ready the AI waits before pitching — a deliberate pause so a
// human batter can settle, and so the fielders can get home. (Was the legacy batterReadyTimer>70 gate +
// the pitchTime>=100 ramp, collapsed into one clock.)
#define AI_PITCH_DELAY 150

static void update_ai_pitching(
    const MatchSession* match, const RefereeState* referee, const HalfInningState* halfInningState,
    AIControllerState* aiController, IntentChannel* channel
)
{
    int pitcherIndex = match->fielding_posts.baseman[0];
    const int playStopped =
        (referee->foul_state != FOUL_STATE_NONE || referee->end_of_inning_state != END_INNING_STATE_NONE ||
         referee->next_pair_state != HR_PAIR_STATE_NONE);

    // Try to pitch when: the pitcher holds the ball at home, play is not stopped for a pending
    // reset, §24 pitch rights are granted, no catching action is in progress, no pitch is already
    // going, the batter has had a moment to settle, and the fielders are home. The AI then DECLARES
    // the pitch's two values directly — no meter to puppeteer, no lock machine to mirror. The engine
    // owns the windup + release.
    if (!playStopped && pitcherIndex != -1 && match->ball.holder == pitcherIndex &&
        match->players[pitcherIndex].fielding.near_home == 1 && halfInningState->pitch_rights == PITCH_RIGHTS_GRANTED &&
        match->catching_action.kind == CATCHING_ACTION_NONE && !match->ball.pitch_in_flight &&
        aiController->batter_ready_timer > AI_PITCH_DELAY) {

        const int catch_team = (match->batting_team + 1) % 2;
        const int catch_begin = team_player_begin(catch_team);
        const int catch_end = team_player_end(catch_team);
        int fielders_home = 1;
        for (int i = catch_begin; i < catch_end; i++) {
            if (player_is_fielding(match, i) && match->players[i].fielding.near_home == 0) {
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

// Steer the controlled fielder by saying where it should be, and say it only when saying it means
// something. The controller decides WHAT is worth declaring — the dead zone, the drift threshold,
// the heartbeat — and the engine decides how the walk happens. Nothing here simulates a keypress,
// counts a throttle, or reads back what it said last time.
static void steer_controlled_fielder(
    const MatchSession* match, AIControllerState* ai, const Vector3D* desired, IntentChannel* channel
)
{
    int index = match->catching.controlled_fielder;
    if (index == -1) return;

    // A different fielder is a different conversation: whatever was said about the last one says
    // nothing about this one. The controlled fielder is durable world state, so noticing this is observation,
    // not read-back.
    if (ai->last_steered_fielder != index) {
        ai->has_declared_move_target = 0;
        ai->last_steered_fielder = index;
    }

    MoveDeclaration decision = decide_move_declaration(
        desired, ai->has_declared_move_target, &ai->last_declared_move_target, ai->frames_since_move_declared
    );

    if (!decision.declare) {
        ai->frames_since_move_declared++;
        return;
    }

    intent_push(channel, (IntentMessage){.kind = INTENT_MOVE_TARGET, .as.move_target.point = decision.point});
    ai->last_declared_move_target = decision.point;
    ai->has_declared_move_target = 1;
    ai->frames_since_move_declared = 0;
}

static void
throw_ball_to_base(const MatchSession* match, const FieldPositions* fieldPositions, BaseID base, IntentChannel* channel)
{
    // Ask the shared throw permission first: no catching action in progress, ball in hand, and not
    // standing inside THROW_TO_BASE_DISTANCE while backing out toward AI_THROW_STANDOFF.
    if (!throw_may_begin(match, fieldPositions, base).allowed) {
        return;
    }

    int catcherIndex = match->fielding_posts.baseman[base];
    int catcherNearHome = 0;
    if (catcherIndex != -1) {
        catcherNearHome = match->players[catcherIndex].fielding.near_home;
    }

    int replacerIndex = match->fielding_posts.cover[base];
    ReplacementState replacerStage = REPLACEMENT_IDLE;
    int replacerBase = -1;
    int replacerMoving = 0;
    if (replacerIndex != -1) {
        replacerStage = match->players[replacerIndex].fielding.replacement;
        replacerBase = match->players[replacerIndex].fielding.replacement_base;
        replacerMoving = match->players[replacerIndex].motion.moving;
    }

    int shouldThrow = should_ai_throw(
        match->ball.holder, match->fielding_posts.baseman[base], catcherNearHome, replacerIndex, replacerStage,
        replacerBase, replacerMoving, base
    );

    if (shouldThrow == 1) {
        // Target and power at once. The engine sizes the windup to the power and actualizes the release;
        // the AI plays no minigame and counts no frames. (A human says the same two values a moment
        // apart — the target when it starts holding, the power when it lets go; the engine owns the
        // release instant for both.)
        intent_push(channel, (IntentMessage){.kind = INTENT_THROW_TARGET, .as.throw_target = {.base = base}});
        intent_push(
            channel, (IntentMessage){.kind = INTENT_THROW_POWER, .as.throw_power = {.power = THROW_POWER_DEFAULT}}
        );
    }
}

void update_catching_ai(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* fieldPositions,
    AIControllerState* aiController, IntentChannel* channel
)
{
    // Update AI pitching
    update_ai_pitching(match, &rules->referee, &rules->half_inning, aiController, channel);

    // (The throw no longer needs an AI-side "finish throwing" step: the engine owns the windup and
    // releases the ball when it completes. throwStage / AI_THROW_LOCK / the meter-watch / the
    // timeout-abort fallback all deleted with it.)

    // if noone has ball and someone is controlled, ai moves him to where the chase ranking says he meets
    // the ball (fielder_behaviours.c).
    if (match->ball.holder == -1 && match->catching.controlled_fielder != -1) {
        // gate on the real execution-side mutex (no catching action in progress) — the AI's duplicate
        // aiActionEventLock/aiLockUpdate is gone.
        if (match->catching_action.kind == CATCHING_ACTION_NONE) {
            if (match->ball.thrown_to == BASE_NONE || match->ball.flight_has_hit_ground == 1) {
                // Where the ranking has this fielder meet the ball, or the soonest place anybody does.
                const int controlled = match->catching.controlled_fielder;
                int rank = 0;
                for (int i = 1; i < RANKED_FIELDERS_COUNT; i++) {
                    if (match->catching.chase_ranking[i] == controlled) rank = i;
                }
                Vector3D target =
                    chase_point(&match->players[controlled].body.location, &match->catching.meeting_point[rank]);
                steer_controlled_fielder(match, aiController, &target, channel);
            }
        }
    }
    // if someone has ball
    if (match->ball.holder != -1) {
        int index3 = get_base_controller(match, &rules->referee, (BaseID)3);
        int index2 = get_base_controller(match, &rules->referee, (BaseID)2);

        BaseID r3BaseAtPitchStart = BASE_NONE;
        int r3IsOnBase = 0;
        if (index3 != -1) {
            r3BaseAtPitchStart = rules->referee.batting_players[player_slot(index3)].base_at_pitch_start;
            r3IsOnBase = (match->players[index3].batting.presence.state == PLAYER_STATE_ON_BASE);
        }

        BaseID r2BaseAtPitchStart = BASE_NONE;
        int r2IsOnBase = 0;
        if (index2 != -1) {
            r2BaseAtPitchStart = rules->referee.batting_players[player_slot(index2)].base_at_pitch_start;
            r2IsOnBase = (match->players[index2].batting.presence.state == PLAYER_STATE_ON_BASE);
        }

        int catcherHomeIndex = match->fielding_posts.baseman[0];
        int holder = match->ball.holder;

        if (should_ai_drop_ball(
                &(rules->referee), r3BaseAtPitchStart, r3IsOnBase, r2BaseAtPitchStart, r2IsOnBase, catcherHomeIndex,
                holder
            )) {
            // Declare the drop and stop there. Whether it is allowed — this catcher still holding
            // the ball, no throw or pitch with a claim on it — is the gate's decision, made once for
            // every producer, so the old AI_DROP_LOCK / dropStage wrapper has nothing left to guard
            // against and no execution-side state left to mirror. `ball.holder` flips to -1 the
            // frame the drop is actualized, which stops any re-issue on its own.
            intent_push(channel, (IntentMessage){.kind = INTENT_DROP_BALL});
        }
        // otherwise we throw or move towards the target base chosen by the catching strategy.
        else {
            CatchingRunnerInfo runners[ROSTER_SIZE];
            int runnerCount = 0;

            const int bat_begin = team_player_begin(match->batting_team);
            const int bat_end = team_player_end(match->batting_team);
            for (int i = bat_begin; i < bat_end; i++) {
                const PlayerInfo* player = &match->players[i];
                if (player->batting.presence.base_id != BASE_NONE) {
                    runners[runnerCount++] = (CatchingRunnerInfo){
                        .threat = player->batting.presence.state == PLAYER_STATE_LEADING ? CATCHING_RUNNER_LEADING
                                  : player->batting.presence.state == PLAYER_STATE_RUNNING && player->path.going_forward
                                      ? CATCHING_RUNNER_ADVANCING
                                      : CATCHING_RUNNER_NOT_A_TARGET,
                        .base = player->batting.presence.base_id,
                    };
                }
            }

            int randomVal = seeded_rand(&aiController->rng_seed, 500);
            int needsFieldBase =
                (rules->half_inning.pitch_rights == PITCH_RIGHTS_NEED_FIELD_BASE &&
                 rules->referee.foul_state == FOUL_STATE_NONE &&
                 rules->referee.end_of_inning_state == END_INNING_STATE_NONE);
            BaseID throwBase = determine_throw_target_base(runners, runnerCount, randomVal, needsFieldBase);

            if (match->catching_action.kind == CATCHING_ACTION_NONE) {
                // Two different jobs share this move, and telling them apart is what keeps the
                // game alive.
                //
                // If the player we are steering IS the catcher of that base, this is "go back to
                // your post" — and for the pitcher it is load-bearing: the AI refuses to pitch
                // until every fielder is home, so a pitcher that caught a throw off its spot has
                // to walk back or the half-inning never resumes.
                //
                // If it is anybody else, this is "bring the ball in so you can throw it" — and
                // then it must stop SHORT. Walk a carrier inside the engine's too-close-to-throw
                // radius and it can neither throw the ball nor hand it over: a deadlock, measured
                // on six of 264 sweep seeds before the stand-off went in.
                int baseman = match->fielding_posts.baseman[throwBase];
                if (match->catching.controlled_fielder != -1 && baseman != -1) {
                    Vector3D target = match->players[baseman].body.home_location;
                    if (match->catching.controlled_fielder != baseman) {
                        Vector3D baseTarget = throw_target_point(fieldPositions, throwBase);
                        target = carry_to_throw_point(
                            &match->players[match->catching.controlled_fielder].body.location, &baseTarget
                        );
                    }
                    steer_controlled_fielder(match, aiController, &target, channel);
                }
            }
            throw_ball_to_base(match, fieldPositions, throwBase, channel);
        }
    }
}
