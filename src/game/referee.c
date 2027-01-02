#include <string.h>
#include "field.h"
#include "tick_outputs.h"
#include "rules_state.h"
#include "world.h"
#include "referee.h"
#include "rules_outs.h"
#include "rules_runs.h"
#include "rules_strikes.h"
#include "base_logic.h"
#include "rules_pure/player_utils.h"
#include "scoring_helpers.h"
#include "base_control.h"
#include "rules_side_change.h"
#include "rules_resolution.h"
#include "rules_pitch_rights.h"
#include "game_record.h"

// Referee-specific timing thresholds, in simulation ticks (independent of real-time playback pace).
// §30: WOUNDING_CATCH_THRESHOLD (referee.h) after a fly catch to initiate a tactical drop; if a drop
// is in flight (dropped_in_flight == 1), allow up to 50 extra ticks for the ~36-tick drop fall.
#define WOUNDING_DROP_FALL_MARGIN 50
#define OUT_OF_BOUNDS_THRESHOLD 100
// §22 Heittely: 2 consecutive fruitless between-pitch throws earn a warning (huomautus); each further
// fruitless throw while warned awards a free walk to the lead runner.
#define DELAY_THROWS_BEFORE_WARNING 2

static void clear_delay_of_game_state(HalfInningState* his)
{
    his->delay_ball_settled_home = 0;
    his->delay_throw_active = 0;
    his->delay_throw_count = 0;
    his->delay_warned = 0;
}

static bool any_runner_actively_running(const MatchSession* game)
{
    const int bat_base = team_player_begin(game->batting_team);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const PlayerUnitState st = game->players[bat_base + slot].batting.presence.state;
        if (st == PLAYER_STATE_RUNNING || st == PLAYER_STATE_ADVANCING_FREELY) return true;
    }
    return false;
}

// Has the current half-inning or home-run-contest pair already ended?
// Once either transition state machine has fired, the remaining timer is a display/reset pause
// and no further outs, runs, free walks, or fouls may be adjudicated.
static int play_has_ended(const RefereeState* referee)
{
    return referee->end_of_inning_state != END_INNING_STATE_NONE || referee->next_pair_state != HR_PAIR_STATE_NONE;
}

// Clears every field of RefereeState. Used by the two entry points below —
// initialize_referee (game setup) and referee_reset_for_new_inning — and by nothing
// outside this file.
static void initialize_referee_state(RefereeState* referee);

static void clear_between_pitch_state(BetweenPitchState* bps)
{
    bps->catch_has_been_made = 0;
    bps->has_ball_hit_ground = 0;
    bps->pitch_result = PITCH_RESULT_NONE;
    bps->bat_outcome = BAT_OUTCOME_NONE;
    bps->batter = -1;
}

// ============================================================================
// Referee Update Pipeline (Milestone 15)
// ============================================================================

static ActiveBatterTurn
active_batter_turn_now(const MatchSession* game, const RefereeState* referee, const HalfInningState* halfInningState)
{
    if (batter_has_become_runner_permanently(halfInningState->strikes)) {
        return BATTER_TURN_NONE;
    }
    int homeController = get_base_controller(game, referee, BASE_HOME);
    if (homeController == -1) {
        return BATTER_TURN_NONE;
    }
    return (game->players[homeController].batting.joker == JOKER_REGULAR) ? BATTER_TURN_REGULAR : BATTER_TURN_JOKER;
}

static bool somebody_starts_safe_from(const RefereeState* referee, BaseID base)
{
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const RefereePlayerState* player = &referee->batting_players[slot];
        if (player->base_at_pitch_start == base && player->current_safety_base == base) return true;
    }
    return false;
}

// §35: an illegal hit does not touch a runner who was well on his way before the pitch. One whose old base another man
// has taken has nothing behind him, so he starts this pitch from the first base ahead that nobody holds: a laiton puts
// him there, and the man at the plate is the only one who starts from home.
static void start_landless_runners_ahead(RefereeState* referee)
{
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const RefereePlayerState* player = &referee->batting_players[slot];
        if (player->current_safety_base != BASE_NONE) continue;
        BaseID start = player->base_at_pitch_start;
        while (base_is_index(start) && somebody_starts_safe_from(referee, start))
            start = base_get_next(start);
        referee->batting_players[slot].base_at_pitch_start = start;
    }
}

static void update_initialization_events(
    const MatchSession* game, RefereeState* referee, const GameEvents* events, BetweenPitchState* betweenPitchState,
    HalfInningState* halfInningState, const Scoreboard* scoreboard
)
{

    // Batter Entered: Initialize safety for the new batter and reset count
    if (events->batter_entered) {
        const int bat_base = team_player_begin(game->batting_team);
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (game->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                referee->batting_players[slot].current_safety_base = BASE_HOME;

                // Taking the bat clears the previous at-bat's verdicts. Being burnt or wounded costs
                // the team an out or a runner, never a place in the batting order (§12), so these
                // are field state with a per-play lifetime. Without it, enforce_legal_state in the
                // next stage shoves the new batter straight back off the field — the batter-
                // reselection deadlock.
                referee->batting_players[slot].status = PLAYER_STATUS_ACTIVE;
                referee->batting_players[slot].has_scored = 0;
                referee->batting_players[slot].run_of_honor_scored = 0;

                // §12 bookkeeping. The half-inning's first REGULAR batter is its opening
                // designation — they are §12(2)'s "vuoron aloittanut pelaaja" — and every later
                // entry by whoever is designated is the "uudestaan lyöntivuoroon" the rule waits
                // for.
                //
                // A joker can bat first (§27 lets one in before the in-turn player has taken the
                // bat) and still is not that opener: §7's "Jokeripelaaja ei vie kenenkään
                // lyöntivuoroa" means it batted beside the order, not inside it, and the regular
                // whose turn it was still has that turn. Designating the joker is not merely the
                // wrong name — §12(2) is decided by comparing the designation against
                // batter_order_index, which only ever names one of the nine regular slots, so a
                // designation sitting on a joker can never equal it and the clause becomes
                // unfirable for the whole half-inning. Measured before the fix: a third of
                // AI-vs-AI half-innings designated a joker.
                const int isRegular = (game->players[pid].batting.joker == JOKER_REGULAR);
                if (halfInningState->last_batter.designated_index == -1) {
                    if (isRegular) {
                        halfInningState->last_batter.designated_index = slot;
                        halfInningState->last_batter.has_batted_again = 0;
                    }
                } else if (slot == halfInningState->last_batter.designated_index) {
                    halfInningState->last_batter.has_batted_again = 1;
                }

                if (isRegular) {
                    // §27: batter_order_index does NOT advance on entry — it advances when this
                    // regular batter permanently becomes a runner (§18), so a base-runner 3rd out
                    // while they still hold home keeps them lyöntivuoroinen next inning.
                    halfInningState->batter_turn = BATTER_TURN_REGULAR;
                    halfInningState->last_batter.last_regular_index = slot;
                } else {
                    // §7: a joker is spent, and takes nobody's batting turn ("Jokeripelaaja ei vie
                    // kenenkään lyöntivuoroa") — so the order index deliberately does not move.
                    halfInningState->batter_turn = BATTER_TURN_JOKER;
                    halfInningState->jokers_left--;
                }
            }
        }
        // Reset strikes, balls, §32 right to leave home, and §22 delay tracking for the new batter
        halfInningState->strikes = 0;
        halfInningState->balls = 0;
        halfInningState->batter_may_leave_home = 0;
        clear_delay_of_game_state(halfInningState);
    }

    // Pitch Released: Snapshot state for the new pitch
    if (events->pitch_released) {
        // 1. Reset Sticky Flags, and name the batter this pitch is thrown to: a run his hit brings is his to bat in
        clear_between_pitch_state(betweenPitchState);
        clear_delay_of_game_state(halfInningState);
        betweenPitchState->batter = get_active_batter_index(game);
        referee->wounding_evaluation_finished = 0;
        referee->wounding_evaluation_active = 0;
        referee->wounding_evaluation_timer = -1;
        referee->foul_timer = -1;
        referee->foul_state = FOUL_STATE_NONE;

        // §32: the in-turn batter may advance from home once the turn's first pitch leaves the hand.
        halfInningState->batter_may_leave_home = 1;

        // 2. Mark that a pitch has been released (for homerun contest pair tracking)
        if (scoreboard->period >= 4) {
            referee->homerun_pair_has_pitch = 1;
        }

        // 3. Snapshot Strike Count & Batting Order Position (for foul resets)
        referee->strikes_at_pitch_start = halfInningState->strikes;
        referee->batter_order_index_at_pitch_start =
            scoreboard->teams[get_batting_team_index(scoreboard)].batter_order_index;

        // 4. Reset pending run flags
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            referee->batting_players[slot].has_pending_run = 0;
            referee->batting_players[slot].has_pending_run_of_honor = 0;
        }

        // 5. Snapshot Base Positions (The "Legal Baseline" for this pitch).
        // Read-before-write: compute prior base control across all slots before mutating any slot's
        // base_at_pitch_start or current_safety_base so slot ordering can never affect the snapshot.
        const int bat_base = team_player_begin(game->batting_team);
        int controlled_at_pitch[ROSTER_SIZE] = {0};
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            const BaseID baseId = game->players[pid].batting.presence.base_id;
            if (base_is_safe_haven(baseId) && get_base_controller(game, referee, baseId) == pid) {
                controlled_at_pitch[slot] = 1;
            }
        }
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (game->players[pid].batting.presence.base_id != BASE_NONE) {
                BaseID baseId = game->players[pid].batting.presence.base_id;

                // Special case: Player is advancing freely.
                // Their "pitch start" base is effectively the destination they are guaranteed to reach:
                // the next base, or further if a walk accepted on the way already gave them more (§39).
                if (game->players[pid].batting.presence.state == PLAYER_STATE_ADVANCING_FREELY) {
                    BaseID destBase;
                    if (baseId == BASE_THIRD)
                        destBase = BASE_HOME_SCORED;
                    else
                        destBase = base_get_next(baseId);
                    if (base_cmp(referee->batting_players[slot].current_safety_base, destBase) > 0) {
                        destBase = referee->batting_players[slot].current_safety_base;
                    }

                    referee->batting_players[slot].base_at_pitch_start = destBase;
                    referee->batting_players[slot].current_safety_base = destBase;
                } else {
                    referee->batting_players[slot].base_at_pitch_start = baseId;

                    int hasSafety = controlled_at_pitch[slot];
                    // Special case: Batter at home is considered to have "safety" in terms of not being irti yet
                    if (game->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                        hasSafety = 1;
                    }

                    referee->batting_players[slot].current_safety_base = hasSafety ? baseId : BASE_NONE;
                }

                // Clear temporary rule states
                referee->batting_players[slot].status = PLAYER_STATUS_ACTIVE;
            } else {
                // Clear base_at_pitch_start for inactive players
                referee->batting_players[slot].base_at_pitch_start = BASE_NONE;
            }
        }

        start_landless_runners_ahead(referee);

        if (scoreboard->period < 4 && halfInningState->batter_turn == BATTER_TURN_NONE) {
            halfInningState->batter_turn = active_batter_turn_now(game, referee, halfInningState);
        }
        referee->batter_turn_at_pitch_start = halfInningState->batter_turn;
    }
}

static void update_foul_play_logic(
    const MatchSession* game, const FieldPositions* fieldPositions, RefereeState* referee,
    HalfInningState* halfInningState, Scoreboard* scoreboard, const GameEvents* events,
    BetweenPitchState* betweenPitchState, RefereeCalls* calls
)
{

    // RESETTING is handled by referee_finalize (post-consolidation stage).
    // Skip all foul logic this frame — consolidation is doing the physical reset.
    if (referee->foul_state == FOUL_STATE_RESETTING) {
        return;
    }

    // Transition 2: DETECTED -> RESETTING (return walk finished, skipped, or fallback timer expired)
    if (referee->foul_state == FOUL_STATE_DETECTED) {
        referee->foul_timer++;
        const int ready_to_reset = (game->return_play.kind == RETURN_FOUL)
                                       ? game->return_play.finished
                                       : (referee->foul_timer > (int)OUT_OF_BOUNDS_THRESHOLD);
        if (ready_to_reset) {
            // Trigger Reset
            referee->foul_state = FOUL_STATE_RESETTING;
            referee->foul_timer = -1;

            // RESTORE LEGAL STATE
            for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
                BaseID restore = referee->batting_players[i].base_at_pitch_start;
                if (restore != BASE_NONE) {
                    referee->batting_players[i].current_safety_base = restore;
                } else {
                    referee->batting_players[i].current_safety_base = BASE_NONE;
                }

                if (restore != BASE_NONE) {
                    referee->batting_players[i].status = PLAYER_STATUS_ACTIVE;
                }

                referee->batting_players[i].has_pending_run = 0;
                referee->batting_players[i].has_pending_run_of_honor = 0;
            }

            // §24 / §27: 1st/2nd-strike foul restores the same batter with pitch rights and batting
            // order intact (undoing any premature advancement if they reached 1st before the foul hit
            // ground); 3rd-strike foul burned the batter (§18(6)), so the next batter needs a fresh
            // pitch-rights round-trip.
            halfInningState->pitch_rights = pitch_rights_after_foul_reset(referee->strikes_at_pitch_start);
            clear_delay_of_game_state(halfInningState);
            if (scoreboard->period < 4) {
                if (referee->strikes_at_pitch_start < 2) {
                    const int battingTeamIndex = get_batting_team_index(scoreboard);
                    scoreboard->teams[battingTeamIndex].batter_order_index = referee->batter_order_index_at_pitch_start;
                    halfInningState->batter_turn = referee->batter_turn_at_pitch_start;
                } else {
                    halfInningState->batter_turn = BATTER_TURN_NONE;
                }
            }
        }
        return;
    }

    // Transition 1: NONE -> DETECTED (Detection)
    // Out of Bounds Logic: triggers on first bounce outside the legal field OR the exact tick an
    // unbounced batted fly ball clears the arena fence height (never once inning/pair has ended).
    const int foul_on_bounce = events->ball_hit_ground && is_ball_out_of_bounds(&game->ball, fieldPositions);
    const int foul_over_fence = events->ball_left_arena;
    if ((foul_on_bounce || foul_over_fence) && betweenPitchState->has_ball_hit_ground == 0 &&
        referee->foul_state == FOUL_STATE_NONE && !play_has_ended(referee)) {
        if (betweenPitchState->bat_outcome == BAT_OUTCOME_HIT && betweenPitchState->catch_has_been_made == 0) {

            // 1. Immediately apply the consequence of the foul (Strike/Out)
            if (referee->strikes_at_pitch_start == 2) {
                halfInningState->outs += 1;
                halfInningState->batter_may_leave_home = 0;
                // §18(6)/§27: 3rd-strike foul burns the batter immediately; advance regular order
                // if the hit frame had not already concluded the turn (e.g. same-tick bounce).
                if (scoreboard->period < 4 && halfInningState->batter_turn == BATTER_TURN_REGULAR) {
                    const int battingTeamIndex = get_batting_team_index(scoreboard);
                    scoreboard->teams[battingTeamIndex].batter_order_index =
                        (scoreboard->teams[battingTeamIndex].batter_order_index + 1) % PLAYERS_IN_TEAM;
                }
                halfInningState->batter_turn = BATTER_TURN_NONE;

                // Mark batter as OUT immediately
                for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
                    if (referee->batting_players[i].base_at_pitch_start == BASE_HOME) {
                        referee->batting_players[i].status = PLAYER_STATUS_OUT;
                        referee->batting_players[i].current_safety_base = BASE_NONE;
                        referee->batting_players[i].base_at_pitch_start = BASE_NONE;
                        break;
                    }
                }
            }

            // 2. Always transition to DETECTED.
            // If this foul caused the inning to end, the Decide phase later in
            // update_referee will instantly upgrade this and abort the foul timer.
            referee->foul_state = FOUL_STATE_DETECTED;
            referee->foul_timer = 0;

            // The hit is illegal, and on the third strike it burns the batter; the screen shows what it costs.
            calls->verdicts.illegal_hit = true;
            if (referee->strikes_at_pitch_start == 2) calls->verdicts.burn = true;
            if (calls->announcement == EVENT_NONE) {
                if (referee->strikes_at_pitch_start == 2) {
                    calls->announcement = EVENT_OUT;
                } else {
                    calls->announcement = EVENT_OUT_OF_BOUNDS;
                }
            }
        }
    }
}

static void update_wounding_logic(
    const MatchSession* game, RefereeState* referee, const GameEvents* events,
    const BetweenPitchState* betweenPitchState, RefereeCalls* calls
)
{
    const int bat_base = team_player_begin(game->batting_team);

    // A. Start Wounding Evaluation (on catch event)
    // Check: fly ball caught (events->catch_made), ball was hit, hasn't hit ground yet, no prior catch
    if (events->catch_made && betweenPitchState->bat_outcome == BAT_OUTCOME_HIT &&
        betweenPitchState->has_ball_hit_ground == 0 && betweenPitchState->catch_has_been_made == 0) {

        // Start evaluation period
        referee->wounding_evaluation_active = 1;
        referee->wounding_evaluation_timer = 0;

        // Mark vulnerable players at this moment
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (game->players[pid].batting.presence.base_id != BASE_NONE) {
                PlayerUnitState phys_state = game->players[pid].batting.presence.state;
                BaseID phys_base = game->players[pid].batting.presence.base_id;
                BaseID ref_baseAtStart = referee->batting_players[slot].base_at_pitch_start;

                bool is_safe = player_is_safe_from_fly(phys_state, phys_base, ref_baseAtStart);
                // §18(1) / §20 / §36: a player who already lost safety on their pitch-start base
                // (e.g., a strike-3 batter or displaced runner) is never safe from a fly catch, even
                // if still physically standing on that base when the catch is made.
                if (phys_state != PLAYER_STATE_ADVANCING_FREELY &&
                    referee->batting_players[slot].current_safety_base != ref_baseAtStart) {
                    is_safe = false;
                }

                // Check if player is vulnerable (not safe from fly ball)
                if (!is_safe) {
                    // Mark this player as vulnerable (WOUND_MARKED)
                    referee->batting_players[slot].status = PLAYER_STATUS_WOUND_MARKED;
                }
            }
        }
    }

    // B. Monitor Wounding Evaluation Period
    if (referee->wounding_evaluation_active) {
        referee->wounding_evaluation_timer++;

        // §30: confirm koppi after 0.5 s (WOUNDING_CATCH_THRESHOLD). Only a ball actually dropped
        // within that window (dropped_in_flight == 1) extends the timer while it falls to ground;
        // throwing the ball never extends the window and never cancels a clean koppi on bounce.
        int threshold = (int)WOUNDING_CATCH_THRESHOLD;
        if (game->ball.dropped_in_flight == 1) {
            threshold += (int)WOUNDING_DROP_FALL_MARGIN;
        }

        // Check for UN-WOUNDING: Ball hit ground before timer expired
        if (game->ball.hit_ground_to_unwound == 1) {
            // Clear evaluation - players are safe!
            referee->wounding_evaluation_active = 0;
            referee->wounding_evaluation_timer = -1;
            // Pass 1: §30 / §20(1) — before clearing wound statuses, find any arriving WOUND_MARKED
            // runner sharing a base with another occupant (WOUND_MARKED_DOUBLE or a leading occupant
            // also WOUND_MARKED) and clear the arriving runner's safety so update_safety_status
            // (immediately below) re-processes them as a clean arrival and runs §20(1)/§42
            // displacement on the occupant. Separate pass so slot order (i < j vs i > j) never matters.
            for (int slot = 0; slot < ROSTER_SIZE; slot++) {
                const int pid = bat_base + slot;
                if (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED) {
                    BaseID sharedBase = referee->batting_players[slot].current_safety_base;
                    if (base_is_safe_haven(sharedBase) && game->players[pid].batting.presence.base_id == sharedBase &&
                        (game->players[pid].batting.presence.state == PLAYER_STATE_ON_BASE ||
                         game->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT)) {
                        for (int j = 0; j < ROSTER_SIZE; j++) {
                            if (j != slot && referee->batting_players[j].current_safety_base == sharedBase &&
                                (referee->batting_players[j].status == PLAYER_STATUS_WOUND_MARKED_DOUBLE ||
                                 referee->batting_players[j].status == PLAYER_STATUS_WOUND_MARKED)) {
                                referee->batting_players[slot].current_safety_base = BASE_NONE;
                                break;
                            }
                        }
                    }
                }
            }
            // Pass 2: restore all marked players to ACTIVE.
            for (int slot = 0; slot < ROSTER_SIZE; slot++) {
                if (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED ||
                    referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED_DOUBLE) {
                    referee->batting_players[slot].status = PLAYER_STATUS_ACTIVE;
                }
            }
        }
        // Timer expired - CONFIRM WOUNDING
        else if (referee->wounding_evaluation_timer > threshold) {
            // The catch stands: a koppi, whether or not anybody was caught off his base.
            calls->verdicts.catch_confirmed = true;

            // Apply wounding to marked players
            for (int slot = 0; slot < ROSTER_SIZE; slot++) {
                const int pid = bat_base + slot;
                if (game->players[pid].batting.presence.base_id != BASE_NONE) {
                    PlayerUnitState state = game->players[pid].batting.presence.state;

                    // Normal wound: WOUND_MARKED -> WOUNDED (if at base) or WOUND_PENDING (if running)
                    if (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED) {
                        // Trigger global event
                        calls->verdicts.wound = true;
                        calls->announcement = EVENT_WOUNDED;
                        referee->batting_players[slot].current_safety_base = BASE_NONE;

                        // Check if player is at a base or running
                        if (state == PLAYER_STATE_ON_BASE || state == PLAYER_STATE_AT_BAT) {
                            // Player at base: Apply WOUNDED immediately
                            referee->batting_players[slot].status = PLAYER_STATUS_WOUNDED;
                        } else {
                            // Player running: Mark as WOUND_PENDING (finalized on arrival or when ball arrives)
                            referee->batting_players[slot].status = PLAYER_STATUS_WOUND_PENDING;
                        }
                    }
                    // Tuplahaava wound: WOUND_MARKED_DOUBLE -> WOUND_PENDING_DOUBLE (keep safety for now)
                    else if (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED_DOUBLE) {
                        // Trigger global event
                        calls->verdicts.wound = true;
                        calls->announcement = EVENT_WOUNDED;

                        // Tuplahaava: Keep safety, set to PENDING_DOUBLE (resolved later)
                        referee->batting_players[slot].status = PLAYER_STATUS_WOUND_PENDING_DOUBLE;
                    }
                }
            }

            // End evaluation period
            referee->wounding_evaluation_active = 0;
            referee->wounding_evaluation_finished = 1;
            referee->wounding_evaluation_timer = -1;
        }
    }
}

static void update_safety_status(const MatchSession* game, RefereeState* referee, RefereeVerdicts* verdicts)
{
    // §19(1) / §35: an illegal hit (laiton lyönti) grants no safety at any target base.
    if (referee->foul_state != FOUL_STATE_NONE) return;

    const int bat_base = team_player_begin(game->batting_team);

    // §20: Collect ONLY newly arrived players (settled on a base where they do not yet hold safety)
    // BEFORE mutating any safety state. Evaluating arrivals against the pre-update snapshot prevents
    // an existing occupant from re-acquiring safety in the same frame after being displaced by an
    // overtaken runner with a higher base_at_pitch_start.
    int arrivals[ROSTER_SIZE];
    int arrivalCount = 0;

    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const PlayerInfo* player = &game->players[bat_base + slot];
        BaseID physicalBase = player->batting.presence.base_id;
        // §18/§34: BASE_HOME safety is granted only on seating/init/foul-restore, never by arrival —
        // a player who lost home safety (strike 3, ball-at-home, or wound) cannot re-acquire it by
        // standing at or returning to BASE_HOME.
        if (physicalBase != BASE_NONE && physicalBase != BASE_HOME &&
            referee->batting_players[slot].status != PLAYER_STATUS_OUT &&
            !(referee->batting_players[slot].has_pending_run_of_honor &&
              referee->batting_players[slot].current_safety_base == BASE_NONE) &&
            (player->batting.presence.state == PLAYER_STATE_ON_BASE ||
             player->batting.presence.state == PLAYER_STATE_AT_BAT) &&
            referee->batting_players[slot].current_safety_base != physicalBase) {
            arrivals[arrivalCount++] = slot;
        }
    }

    // Order same-frame arrivals:
    // 1. Higher destination base first (BASE_HOME_SCORED > THIRD > SECOND > FIRST > HOME), so a
    //    runner vacating base B by reaching B+1 clears B before another runner arriving at B runs
    //    displacement or §36 tuplahaava — even when overtaking has inverted base_at_pitch_start.
    // 2. For a true same-frame tie at the SAME base, higher base_at_pitch_start first so the
    //    trailing runner runs last and holds safety deterministically.
    for (int i = 0; i < arrivalCount - 1; i++) {
        for (int j = i + 1; j < arrivalCount; j++) {
            int pi = arrivals[i];
            int pj = arrivals[j];
            BaseID physI = game->players[bat_base + pi].batting.presence.base_id;
            BaseID physJ = game->players[bat_base + pj].batting.presence.base_id;
            int swap = 0;
            if (physI < physJ) {
                swap = 1;
            } else if (physI == physJ) {
                BaseID startI = referee->batting_players[pi].base_at_pitch_start;
                BaseID startJ = referee->batting_players[pj].base_at_pitch_start;
                if (startI < startJ) {
                    swap = 1;
                }
            }
            if (swap) {
                arrivals[i] = pj;
                arrivals[j] = pi;
            }
        }
    }

    // 2.5 Safety Acquisition & Displacement (§20 / §36 / §42)
    for (int idx = 0; idx < arrivalCount; idx++) {
        int slot = arrivals[idx];
        const PlayerInfo* player = &game->players[bat_base + slot];
        BaseID physicalBase = player->batting.presence.base_id;

        // Don't grant safety if wound status is WOUNDED or WOUND_PENDING;
        // safety was already stripped and must not be restored.
        int isWounded =
            (referee->batting_players[slot].status == PLAYER_STATUS_WOUNDED ||
             referee->batting_players[slot].status == PLAYER_STATUS_WOUND_PENDING ||
             referee->batting_players[slot].status == PLAYER_STATUS_WOUND_PENDING_DOUBLE);

        // A runner whose accepted walk already carried him past this base keeps the walk's base (§39):
        // only a walk puts safety ahead of the body, and enforce_legal_state sends him on to it.
        const int walk_carries_further = base_cmp(referee->batting_players[slot].current_safety_base, physicalBase) > 0;
        if (!isWounded && !walk_carries_further) {
            referee->batting_players[slot].current_safety_base = physicalBase;
            // Ehtiminen: he is safe on a field base, however he ran there — even if he lost his last base's safety on
            // the way. A run is its own verdict.
            if (physicalBase == BASE_FIRST || physicalBase == BASE_SECOND || physicalBase == BASE_THIRD) {
                verdicts->reached_base_safely = true;
            }
        }

        // Only the four safe havens (HOME..THIRD) have single-occupancy displacement or tuplahaava.
        // Multiple runners crossing home (BASE_HOME_SCORED) never displace each other.
        if (!base_is_safe_haven(physicalBase)) {
            continue;
        }

        // Check if this arriving player is marked for a wound
        int isWoundPending = (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_PENDING) ||
                             (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_PENDING_DOUBLE) ||
                             (referee->batting_players[slot].status == PLAYER_STATUS_WOUNDED) ||
                             (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED) ||
                             (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_MARKED_DOUBLE);

        if (isWoundPending) {
            // §36 TUPLAHAAVA: Do not displace. Mark existing occupants for Tuplahaava.
            for (int j = 0; j < ROSTER_SIZE; j++) {
                if (slot == j) continue;

                if (referee->batting_players[j].current_safety_base == physicalBase) {
                    // Don't downgrade stricter wound states
                    if (referee->batting_players[j].status == PLAYER_STATUS_WOUND_MARKED ||
                        referee->batting_players[j].status == PLAYER_STATUS_WOUND_PENDING) {
                        continue;
                    }

                    // If the timer has already expired (arriving player has pending wound),
                    // immediately set the occupant to pending as well.
                    if (referee->batting_players[slot].status == PLAYER_STATUS_WOUND_PENDING ||
                        referee->batting_players[slot].status == PLAYER_STATUS_WOUND_PENDING_DOUBLE ||
                        referee->batting_players[slot].status == PLAYER_STATUS_WOUNDED) {
                        referee->batting_players[j].status = PLAYER_STATUS_WOUND_PENDING_DOUBLE;
                    } else {
                        referee->batting_players[j].status = PLAYER_STATUS_WOUND_MARKED_DOUBLE;
                    }
                    // Occupant keeps safety until tuplahaava resolves.
                }
            }
        } else {
            // §20(1): Displace prior occupant (last legal arrival holds safety).
            for (int j = 0; j < ROSTER_SIZE; j++) {
                if (slot == j) continue;

                if (referee->batting_players[j].current_safety_base == physicalBase) {
                    referee->batting_players[j].current_safety_base = BASE_NONE;
                    // §42: If this pitch's run-of-honor batter is displaced off 3rd by an overtaken
                    // runner arriving legally after them, retire them cleanly to the home side
                    // without a burn or panic run. (A pending run of honor waits for fair/foul/catch
                    // resolution in resolve_pending_runs before setting has_scored.)
                    if (is_displaced_run_of_honor_batter(
                            physicalBase, referee->batting_players[j].base_at_pitch_start,
                            referee->batting_players[j].run_of_honor_scored,
                            referee->batting_players[j].has_pending_run_of_honor
                        )) {
                        if (referee->batting_players[j].run_of_honor_scored) {
                            referee->batting_players[j].has_scored = 1;
                        }
                    }
                }
            }
        }
    }
}

// §28/§12: three outs ends the half-inning immediately — nothing after counts. A per-player rule loop
// (update_force_outs / update_tuplahaava_logic) can resolve TWO runners out in the SAME frame, before the
// end-of-inning state machine (which runs later in the frame) can stop it — pushing a normal/super inning
// to a spurious 4th out (bug #6, seed 0xFD7261D4). This caps the count: record an out only while < 3. The
// homerun contest (period >= 4) accumulates outs differently, so it is left uncapped. The caller still
// sets the player's status OUT regardless — a would-be 4th out's status is harmless (the inning resets).
static void record_out_capped(HalfInningState* halfInningState, const Scoreboard* scoreboard, RefereeCalls* calls)
{
    if (scoreboard->period < 4 && halfInningState->outs >= 3) return;
    halfInningState->outs += 1;
    calls->announcement = EVENT_OUT;
    calls->verdicts.burn = true;
}

static int update_force_outs(
    const MatchSession* game, const Scoreboard* scoreboard, RefereeState* referee, HalfInningState* halfInningState,
    int ballAtBase, RefereeCalls* calls
)
{
    int safety_stripped = 0;

    // Once the half-inning or contest pair is ending, no further outs or safety removals are recorded.
    // Mirrors the run paths' guard (update_runs / resolve_pending_runs).
    if (play_has_ended(referee)) return 0;

    // Check for Force Outs (§33) and Safety Removal (§20(3))
    if (ballAtBase != -1) {
        const int bat_base = team_player_begin(game->batting_team);
        for (int i = 0; i < ROSTER_SIZE; i++) {
            const PlayerInfo* player = &game->players[bat_base + i];

            // Only check active players not already retired (§41/§42) or resolved (§33/§36).
            // Skipping WOUNDED/OUT prevents a same-frame overwrite when update_wounding_logic
            // confirms a wound (clearing safety while base_id is still B) and the ball is at B+1.
            if (player->batting.presence.base_id == BASE_NONE) continue;
            if (referee->batting_players[i].has_scored) continue;
            if (referee->batting_players[i].status == PLAYER_STATUS_OUT ||
                referee->batting_players[i].status == PLAYER_STATUS_WOUNDED) {
                continue;
            }
            // §36: a koppi-doomed runner's fate is update_tuplahaava_logic's alone — burnt if the ball
            // beats him to his next base, wounded when he reaches it. Judged here as well, he was burnt on
            // the very frame he arrived (no safety is granted to a doomed runner) by a ball held one base
            // further on, before that logic could wound him.
            if (referee->batting_players[i].status == PLAYER_STATUS_WOUND_PENDING ||
                referee->batting_players[i].status == PLAYER_STATUS_WOUND_PENDING_DOUBLE) {
                continue;
            }
            if (referee->batting_players[i].has_pending_run_of_honor &&
                referee->batting_players[i].current_safety_base == BASE_NONE) {
                continue;
            }

            BaseID ballBaseId = (BaseID)ballAtBase;
            BaseID checkBaseId;

            if (ballBaseId == BASE_HOME) {
                checkBaseId = BASE_THIRD; // Home base forces runner from 3rd
            } else {
                checkBaseId = (BaseID)(ballAtBase - 1);
            }

            // A. Force Out / Burning (§33)
            int has_safety_at_current =
                (referee->batting_players[i].current_safety_base == player->batting.presence.base_id);
            int is_protected =
                (player->batting.presence.state == PLAYER_STATE_ON_BASE ||
                 player->batting.presence.state == PLAYER_STATE_AT_BAT);
            int is_safe_from_force_out = has_safety_at_current && is_protected;
            // §39: while a free-walk offer is open, the entitled runner cannot be burned at the base(s)
            // the walk awards (e.g., 3rd-base runner running home on a 2nd väärä while the human decides).
            // Declining the offer clears offers.free_walk and immediately restores normal §33 burning.
            const int protected_by_free_walk_offer = game->offers.free_walk == 1 &&
                                                     (bat_base + i) == game->free_walk.runner &&
                                                     base_cmp(checkBaseId, game->free_walk.from) >= 0 &&
                                                     base_cmp(base_get_next(checkBaseId), game->free_walk.to) <= 0;

            if (is_runner_burnt_in_base_race(
                    player->batting.presence.base_id, is_safe_from_force_out, checkBaseId,
                    player->batting.presence.state == PLAYER_STATE_ADVANCING_FREELY || protected_by_free_walk_offer,
                    referee->foul_state != FOUL_STATE_NONE
                )) {

                referee->batting_players[i].status = PLAYER_STATUS_OUT;
                record_out_capped(halfInningState, scoreboard, calls); // §12(1): never a spurious 4th

                // Remove safety if they had it at this base
                if (has_safety_at_current) {
                    referee->batting_players[i].current_safety_base = BASE_NONE;
                }
            }

            // B. Safety Removal (§20(3): ball held at the player's safe base while they are off it).
            // Disabled during a foul: §29 voids the hit's play and restores players to pitch-start bases,
            // so returning the ball home during the foul grace period must not strip safety before reset.
            if (referee->foul_state == FOUL_STATE_NONE) {
                BaseID player_safety_base = referee->batting_players[i].current_safety_base;

                if (player_safety_base != BASE_NONE && player_safety_base == (BaseID)ballAtBase) {
                    if (!is_protected) {
                        // Player has safety here but is "irti" - lose safety and must run
                        referee->batting_players[i].current_safety_base = BASE_NONE;
                        safety_stripped = 1;
                    }
                }
            }
        }
    }
    return safety_stripped;
}

// §22 Heittely (delay of game): after the ball has settled at home with pitch rights granted and no
// runner actively running, repeated fruitless throws away from home earn a warning (huomautus) first
// and then a free walk to the lead runner. Any pitch, new batter, burn, §20(3) safety strip, or runner
// advancement resets the streak; §24 pitch-rights throws and return throws to home are never penalized.
static bool any_runner_running_forward(const MatchSession* game)
{
    const int begin = team_player_begin(game->batting_team);
    for (int i = 0; i < ROSTER_SIZE; i++) {
        const PlayerInfo* p = &game->players[begin + i];
        if (p->batting.presence.state == PLAYER_STATE_RUNNING && p->path.going_forward == 1) return true;
    }
    return false;
}

static void update_delay_of_game_logic(
    const MatchSession* game, RefereeState* referee, HalfInningState* his, int ballAtBase, int safety_stripped,
    int out_recorded, RefereeCalls* calls
)
{
    if (play_has_ended(referee) || referee->foul_state != FOUL_STATE_NONE || referee->wounding_evaluation_active) {
        his->delay_throw_active = 0;
        return;
    }

    if (out_recorded || safety_stripped || game->events.player_arrived_at_base) {
        his->delay_throw_active = 0;
        his->delay_throw_count = 0;
        his->delay_warned = 0;
        return;
    }

    const bool runners_running = any_runner_actively_running(game);
    const bool runners_advancing = any_runner_running_forward(game);
    if (his->pitch_rights == PITCH_RIGHTS_GRANTED && ballAtBase == BASE_HOME && !runners_running &&
        !game->ball.pitch_in_flight) {
        his->delay_ball_settled_home = 1;
    }

    if (game->events.throw_released && his->delay_ball_settled_home && his->pitch_rights == PITCH_RIGHTS_GRANTED &&
        !runners_advancing && game->ball.thrown_to != BASE_NONE && game->ball.thrown_to != BASE_HOME) {
        his->delay_throw_active = 1;
        return;
    }

    if (his->delay_throw_active && any_runner_running_forward(game)) {
        his->delay_throw_active = 0;
        return;
    }

    if (his->delay_throw_active && (game->ball.holder != -1 || game->ball.on_ground)) {
        his->delay_throw_active = 0;
        his->delay_throw_count++;
        if (!his->delay_warned && his->delay_throw_count >= DELAY_THROWS_BEFORE_WARNING) {
            his->delay_warned = 1;
            calls->verdicts.delay_warning = true;
            if (calls->announcement == EVENT_NONE) {
                calls->announcement = EVENT_DELAY_WARNING;
            }
        } else if (his->delay_warned) {
            referee->delay_free_walk_triggered = 1;
            his->delay_throw_count = 0;
        }
    }
}

static int ball_is_at_target_base(BaseID target, int ballAtBase)
{
    return base_to_int_index(target) == ballAtBase || (target == BASE_HOME_SCORED && ballAtBase == 0);
}

static void update_tuplahaava_logic(
    const MatchSession* game, const Scoreboard* scoreboard, RefereeState* referee, HalfInningState* halfInningState,
    int ballAtBase, RefereeCalls* calls
)
{

    // No further outs once the half-inning or contest pair is ending (see update_force_outs).
    if (play_has_ended(referee)) return;

    // Tuplahaava Exceptions (Explicit Logic from game_analysis.c)
    // These checks must run every frame, not just when ball is at a base
    const int bat_base = team_player_begin(game->batting_team);
    for (int i = 0; i < ROSTER_SIZE; i++) {
        const PlayerInfo* player = &game->players[bat_base + i];

        // Only check active players with Tuplahaava wounds
        if (referee->batting_players[i].status == PLAYER_STATUS_WOUND_PENDING_DOUBLE) {

            BaseID source = referee->batting_players[i].base_at_pitch_start;
            BaseID next = base_get_next(source);
            BaseID currentBase = player->batting.presence.base_id;
            // In-between: RUNNING or LEADING (actively between bases)
            int is_in_between =
                (player->batting.presence.state == PLAYER_STATE_RUNNING ||
                 player->batting.presence.state == PLAYER_STATE_LEADING);

            if (is_in_between && ballAtBase != -1) {
                // Exception 2: Ball at NEXT base (including home for 3rd -> HOME_SCORED) -> OUT
                if (ball_is_at_target_base(next, ballAtBase)) {
                    referee->batting_players[i].status = PLAYER_STATUS_OUT;
                    record_out_capped(halfInningState, scoreboard, calls); // §28: never a spurious 4th
                    referee->batting_players[i].current_safety_base = BASE_NONE; // Clear source safety
                }
                // Exception 1: Ball at SOURCE base -> Lose Safety, become WOUNDED
                else if (base_to_int_index(source) == ballAtBase) {
                    referee->batting_players[i].current_safety_base = BASE_NONE;
                    referee->batting_players[i].status = PLAYER_STATUS_WOUNDED;
                }
            } else if (player->batting.presence.state == PLAYER_STATE_ON_BASE ||
                       player->batting.presence.state == PLAYER_STATE_AT_BAT) {
                // Player arrived at a base -> finalize Tuplahaava as WOUNDED
                if (currentBase != BASE_NONE) {
                    referee->batting_players[i].current_safety_base = BASE_NONE;
                    referee->batting_players[i].status = PLAYER_STATUS_WOUNDED;
                }
            }
        }

        // Handle regular WOUND_PENDING (non-tuplahaava) players
        if (referee->batting_players[i].status == PLAYER_STATUS_WOUND_PENDING) {

            BaseID currentBase = player->batting.presence.base_id;
            BaseID next = base_get_next(currentBase);
            // In-between: RUNNING or LEADING (actively between bases)
            // Note: ADVANCING_FREELY is treated like ON_BASE (safe at next base)
            int is_in_between =
                (player->batting.presence.state == PLAYER_STATE_RUNNING ||
                 player->batting.presence.state == PLAYER_STATE_LEADING);

            if (is_in_between && ballAtBase != -1) {
                // Ball at NEXT base -> OUT
                if (ball_is_at_target_base(next, ballAtBase)) {
                    referee->batting_players[i].status = PLAYER_STATUS_OUT;
                    record_out_capped(halfInningState, scoreboard, calls); // §12(1): never a spurious 4th
                    referee->batting_players[i].current_safety_base = BASE_NONE;
                }
            } else if (player->batting.presence.state == PLAYER_STATE_ON_BASE ||
                       player->batting.presence.state == PLAYER_STATE_AT_BAT) {
                // Player arrived at any base (ON_BASE or AT_BAT) -> finalize as WOUNDED
                if (currentBase != BASE_NONE) {
                    referee->batting_players[i].current_safety_base = BASE_NONE;
                    referee->batting_players[i].status = PLAYER_STATUS_WOUNDED;
                }
            }
        }
    }
}

// §41/§42: the batting team scores one run, made by the batting team's player in roster slot `slot`. Every
// scoring path ends here, and this is the ONLY thing those paths share: the score, the half-inning's count, the
// announcement and the game's record, which credits the run to whoever batted the pitch in play when his hit
// brought it. What the run then implies is specific to the rule that awarded it and deliberately stays at the
// call site: which player flag it sets (`has_scored` removes the player; `run_of_honor_scored` leaves them on
// third unless displaced under §42). Folding those in would need a mode flag per rule — four rules wearing one
// name.
static void award_run(
    Scoreboard* scoreboard, HalfInningState* halfInningState, GameRecord* record,
    const BetweenPitchState* betweenPitchState, int slot, RunKind kind, RefereeCalls* calls
)
{
    const int battingTeamIndex = get_batting_team_index(scoreboard);
    halfInningState->runs_in_inning += 1;
    calls->verdicts.run_scored = true;
    calls->announcement = EVENT_RUN_SCORED;
    const int batted_in_by = (betweenPitchState->bat_outcome == BAT_OUTCOME_HIT) ? betweenPitchState->batter : -1;
    game_record_credit_run(record, scoreboard, team_player_id(battingTeamIndex, slot), kind, batted_in_by);

    // §12: "kahden saadun juoksun ja kunkin kahden lisäjuoksun jälkeen" — every EVEN-numbered run of
    // the half-inning re-designates the last batter, and the official interpretation says exactly
    // that ("aina sisävuoron parillisen juoksun lyöjä"). Runs of honour count, so this belongs here,
    // in the one place every run passes through, and not at the three call sites. The homerun
    // contest (period 4+) ends by its own pair counter, so §12 has nothing to say there.
    if (scoreboard->period < 4 && halfInningState->runs_in_inning % 2 == 0) {
        halfInningState->last_batter.designated_index = designate_last_batter(
            halfInningState->last_batter.last_regular_index, halfInningState->last_batter.designated_index
        );
        halfInningState->last_batter.has_batted_again = 0;
        halfInningState->last_batter.turn_exhausted = 0;
        halfInningState->last_batter.regular_order_spent = 0;
    }
}

// The period-end test that follows every award. `should_period_end` (rules_pure) is the rule itself; the
// duplication was only ever the four scoreboard-derived arguments it always reads. Bug #1 was one of these
// five sites missing the check entirely — a shape that is now unrepresentable.
static void
end_period_if_decided(HalfInningState* halfInningState, const Scoreboard* scoreboard, const GameRecord* record)
{
    const int battingTeamIndex = get_batting_team_index(scoreboard);
    const int catchingTeamIndex = (battingTeamIndex + 1) % 2;

    if (should_period_end(
            scoreboard, game_record_current_runs(record, scoreboard, battingTeamIndex),
            game_record_current_runs(record, scoreboard, catchingTeamIndex),
            game_record_completed_runs(record, 0, battingTeamIndex),
            game_record_completed_runs(record, 0, catchingTeamIndex)
        )) {
        halfInningState->end_period = 1;
    }
}

static void update_runs(
    const MatchSession* game, RefereeState* referee, HalfInningState* halfInningState,
    BetweenPitchState* betweenPitchState, Scoreboard* scoreboard, GameRecord* record, RefereeCalls* calls
)
{

    // 4. Check for Runs (§41/42)
    // We trigger this check if ANY player arrived at a base this frame.
    if (game->events.player_arrived_at_base) {

        int isBallInAir = (betweenPitchState->catch_has_been_made == 0 && betweenPitchState->has_ball_hit_ground == 0);
        int isCatchPending = (referee->wounding_evaluation_active == 1);

        const int bat_base = team_player_begin(game->batting_team);

        // Case A: Pending Run (Ball in Air OR Catch Evaluation Active)
        // Don't mark new pending runs if foul, end-of-inning, or contest pair end has been decided
        if ((isBallInAir || isCatchPending) && !play_has_ended(referee) && referee->foul_state == FOUL_STATE_NONE) {
            for (int i = 0; i < ROSTER_SIZE; i++) {
                const PlayerInfo* player = &game->players[bat_base + i];
                if (player->batting.presence.base_id != BASE_NONE) {
                    int isWounded = (player->batting.presence.state == PLAYER_STATE_WOUNDED) ||
                                    (referee->batting_players[i].status >= PLAYER_STATUS_WOUND_MARKED);

                    // Check for potential run
                    int regularRun = is_regular_run(player->batting.presence.base_id, isWounded);

                    int runOfHonor = is_run_of_honor(
                        player->batting.presence.base_id, referee->batting_players[i].base_at_pitch_start, isWounded,
                        referee->batting_players[i].run_of_honor_scored,
                        betweenPitchState->bat_outcome == BAT_OUTCOME_HIT
                    );

                    if (regularRun && !referee->batting_players[i].has_scored) {
                        referee->batting_players[i].has_pending_run = 1;
                    }
                    if (runOfHonor) {
                        referee->batting_players[i].has_pending_run_of_honor = 1;
                    }
                }
            }
        }
        // Case B: Ball Grounded or Catch Confirmed (Immediate Run)
        else if ((betweenPitchState->catch_has_been_made == 1 || betweenPitchState->has_ball_hit_ground == 1) &&
                 referee->wounding_evaluation_active == 0 && !play_has_ended(referee) &&
                 referee->foul_state == FOUL_STATE_NONE) {

            // Check all players
            for (int i = 0; i < ROSTER_SIZE; i++) {
                const PlayerInfo* player = &game->players[bat_base + i];
                if (player->batting.presence.base_id != BASE_NONE) {
                    // Player is wounded if EITHER physical state says so OR referee has already
                    // decided they're doomed (status may not be reflected physically yet due to
                    // pipeline ordering: referee decides before consolidation enforces)
                    int isWounded = (player->batting.presence.state == PLAYER_STATE_WOUNDED) ||
                                    (referee->batting_players[i].status >= PLAYER_STATUS_WOUND_MARKED);

                    int regularRun = is_regular_run(player->batting.presence.base_id, isWounded);

                    int runOfHonor = is_run_of_honor(
                        player->batting.presence.base_id, referee->batting_players[i].base_at_pitch_start, isWounded,
                        referee->batting_players[i].run_of_honor_scored,
                        betweenPitchState->bat_outcome == BAT_OUTCOME_HIT
                    );

                    // Skip players whose run is already pending (resolve_pending_runs resolves them
                    // right after this stage) or already scored, preventing same-tick double-counts.
                    if (regularRun && !referee->batting_players[i].has_scored &&
                        !referee->batting_players[i].has_pending_run) {
                        award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_REGULAR, calls);

                        referee->batting_players[i].has_scored = 1;
                    } else if (runOfHonor && !referee->batting_players[i].has_pending_run_of_honor) {
                        award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_KUNNARI, calls);

                        referee->batting_players[i].run_of_honor_scored = 1;
                        if (scoreboard->period >= 4) {
                            // §8 (Kotiutuskilpailu): no tuplajuoksu opportunity — the run-of-honor
                            // batter leaves 3rd immediately and walks home via enforce_legal_state.
                            referee->batting_players[i].has_scored = 1;
                            referee->batting_players[i].current_safety_base = BASE_NONE;
                        }
                        // Normal play: do NOT set has_scored=1, as Run of Honor players stay at 3rd
                        // unless an overtaken runner later displaces them off 3rd (§42 in update_safety_status).
                    }
                }
            }

            end_period_if_decided(halfInningState, scoreboard, record);
        }
    }
}

static void update_strikes(const RefereeState* referee, HalfInningState* halfInningState, const GameEvents* events)
{
    if (play_has_ended(referee)) return;
    // 5. Strike Management
    // The referee is the sole authority on counting strikes based on physical events.
    if (events->ball_hit_by_bat || events->ball_missed_by_bat) {
        halfInningState->strikes += 1;
    }
}

// §18(1): once the batter has received 3 correct pitches, they have permanently become a runner
// and no longer hold safety at home — they cannot retreat to AT_BAT and can be burned at 1st.
static void strip_home_safety_on_strike_three(RefereeState* referee, const HalfInningState* halfInningState)
{
    if (referee->foul_state != FOUL_STATE_NONE) return;
    if (!batter_has_become_runner_permanently(halfInningState->strikes)) return;

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        if (referee->batting_players[i].current_safety_base == BASE_HOME) {
            referee->batting_players[i].current_safety_base = BASE_NONE;
        }
    }
}

static void update_pitch_resolution(
    const MatchSession* game, const RefereeState* referee, HalfInningState* halfInningState,
    BetweenPitchState* betweenPitchState, const GameEvents* events, RefereeCalls* calls
)
{
    // Check if a pitch has physically concluded (hit ground) while still logically active
    if (events->ball_hit_ground && game->ball.pitch_in_flight) {

        if (betweenPitchState->bat_outcome == BAT_OUTCOME_NONE) {
            // No swing: resolve by ball position (strike zone check)
            PitchResult result = determine_pitch_result(game->ball.location.x, PLATE_WIDTH);

            if (!play_has_ended(referee)) {
                if (result == PITCH_RESULT_STRIKE) {
                    halfInningState->strikes += 1;
                    calls->verdicts.strike = true;
                    calls->announcement = EVENT_STRIKE;
                } else if (result == PITCH_RESULT_BALL) {
                    halfInningState->balls += 1;
                    calls->verdicts.ball = true;
                    calls->announcement = EVENT_BALL;
                }
            }

            betweenPitchState->pitch_result = result;
        } else {
            // Swing happened: strike already counted by update_strikes, just signal resolution
            betweenPitchState->pitch_result = PITCH_RESULT_STRIKE;
        }
    }
}

// §8 (Kotiutuskilpailu): on the 3rd wrong pitch to a pair, the batting team immediately receives
// 2 runs (runner and batter) with no free-walk offer, and the pair ends.
static int update_contest_three_wrong_pitches(
    const MatchSession* game, RefereeState* referee, HalfInningState* halfInningState,
    const BetweenPitchState* betweenPitchState, Scoreboard* scoreboard, GameRecord* record, const GameEvents* events,
    RefereeCalls* calls
)
{
    if (scoreboard->period < 4 || play_has_ended(referee)) return 0;
    if (!events->ball_hit_ground || !game->ball.pitch_in_flight) return 0;
    if (betweenPitchState->pitch_result != PITCH_RESULT_BALL) return 0;
    if (contest_wrong_pitch_outcome(halfInningState->balls) != CONTEST_WRONG_PITCH_TWO_RUNS) return 0;

    int runnerIndex = -1;
    int batterIndex = -1;
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        if (referee->batting_players[i].base_at_pitch_start == BASE_THIRD) {
            runnerIndex = i;
        }
        if (referee->batting_players[i].base_at_pitch_start == BASE_HOME) {
            batterIndex = i;
        }
    }

    if (runnerIndex == -1) return 0;
    if (referee->batting_players[runnerIndex].status != PLAYER_STATUS_ACTIVE &&
        !referee->batting_players[runnerIndex].has_scored) {
        return 0;
    }

    if (!referee->batting_players[runnerIndex].has_scored) {
        referee->batting_players[runnerIndex].base_at_pitch_start = BASE_HOME_SCORED;
        referee->batting_players[runnerIndex].current_safety_base = BASE_HOME_SCORED;
        referee->batting_players[runnerIndex].has_scored = 1;
        award_run(scoreboard, halfInningState, record, betweenPitchState, runnerIndex, RUN_KIND_REGULAR, calls);
    }

    if (batterIndex != -1 && !referee->batting_players[batterIndex].has_scored &&
        referee->batting_players[batterIndex].status == PLAYER_STATUS_ACTIVE) {
        referee->batting_players[batterIndex].base_at_pitch_start = BASE_HOME_SCORED;
        referee->batting_players[batterIndex].current_safety_base = BASE_HOME_SCORED;
        referee->batting_players[batterIndex].has_scored = 1;
        award_run(scoreboard, halfInningState, record, betweenPitchState, batterIndex, RUN_KIND_REGULAR, calls);
    }

    calls->verdicts.two_runs_scored = true;
    calls->announcement = EVENT_TWO_RUNS_SCORED;
    end_period_if_decided(halfInningState, scoreboard, record);
    halfInningState->balls = 0;
    return 1;
}

static int update_free_walk_resolution(
    RefereeState* referee, HalfInningState* halfInningState, const BetweenPitchState* betweenPitchState,
    Scoreboard* scoreboard, GameRecord* record, const FreeWalkEntitlement* freeWalk, const GameEvents* events,
    RefereeCalls* calls
)
{
    // No free walk processing once end-of-inning or contest pair end has been decided
    if (play_has_ended(referee)) return 0;

    // 6. Free Walk Resolution
    if (events->free_walk_accepted && freeWalk->runner != -1) {
        int i = player_slot(freeWalk->runner);
        BaseID targetBase = freeWalk->to;
        int contest_pair_resolved = 0;

        // Guard against same-tick status/scoring races: if this runner was already called OUT,
        // WOUNDED, or SCORED earlier in this tick, they cannot claim the walk or double-score.
        if (referee->batting_players[i].status != PLAYER_STATUS_ACTIVE || referee->batting_players[i].has_scored) {
            return 0;
        }

        if (scoreboard->period >= 4) {
            // §8 (Kotiutuskilpailu): accepting the 2-wrong free walk scores the 3rd-base runner
            // and ends the pair immediately (3 wrong pitches is resolved directly on pitch landing).
            referee->batting_players[i].base_at_pitch_start = BASE_HOME_SCORED;
            referee->batting_players[i].current_safety_base = BASE_HOME_SCORED;
            referee->batting_players[i].has_scored = 1;

            award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_REGULAR, calls);
            end_period_if_decided(halfInningState, scoreboard, record);
            contest_pair_resolved = 1;
            halfInningState->balls = 0;

        } else {
            // Normal Game Logic (§26: do NOT reset balls — every subsequent wrong pitch to the
            // same batter grants another free walk; balls resets on batter_entered / inning end).
            if (targetBase != BASE_HOME_SCORED) {
                // Advance to target base (from+1 normally, or BASE_SECOND on a 3rd wrong pitch to an
                // empty field) without downgrading a runner who already holds safety further ahead.
                if (targetBase != BASE_NONE &&
                    base_cmp(referee->batting_players[i].current_safety_base, targetBase) < 0) {
                    referee->batting_players[i].base_at_pitch_start = targetBase;
                    referee->batting_players[i].current_safety_base = targetBase;
                    for (int j = 0; j < PLAYERS_IN_TEAM + JOKER_COUNT; j++) {
                        if (j != i && referee->batting_players[j].current_safety_base == targetBase) {
                            referee->batting_players[j].current_safety_base = BASE_NONE;
                        }
                    }
                }
            } else {
                // Score directly (3rd-base walk-in, or §26 last-batter 3rd wrong pitch to empty field):
                // no physical run needed; enforce_legal_state removes the scored player.
                referee->batting_players[i].base_at_pitch_start = BASE_HOME_SCORED;
                referee->batting_players[i].current_safety_base = BASE_HOME_SCORED;
                referee->batting_players[i].has_scored = 1;

                // Add run
                award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_REGULAR, calls);

                end_period_if_decided(halfInningState, scoreboard, record);
            }
        }

        return contest_pair_resolved;
    }

    return 0;
}

static void resolve_pending_runs(
    RefereeState* referee, HalfInningState* halfInningState, BetweenPitchState* betweenPitchState,
    Scoreboard* scoreboard, GameRecord* record, RefereeCalls* calls
)
{
    // No run resolution once end-of-inning or contest pair end has been decided
    if (play_has_ended(referee)) return;

    // Trigger 0: Foul Already Detected (e.g., over-the-fence fly ball before outer ground contact)
    if (referee->foul_state != FOUL_STATE_NONE) {
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            referee->batting_players[i].has_pending_run = 0;
            referee->batting_players[i].has_pending_run_of_honor = 0;
        }
        return;
    }

    // Trigger 1: Ball Hit Ground (Final Verdict)
    if (betweenPitchState->has_ball_hit_ground) {
        {
            // SAFE HIT: Cash In all pending runs
            for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
                if (referee->batting_players[i].has_pending_run) {
                    if (!referee->batting_players[i].has_scored) {
                        // Award Regular Run
                        award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_REGULAR, calls);
                        referee->batting_players[i].has_scored = 1;
                    }
                    referee->batting_players[i].has_pending_run = 0;
                }
                if (referee->batting_players[i].has_pending_run_of_honor) {
                    if (!referee->batting_players[i].run_of_honor_scored) {
                        // Award Run of Honor
                        award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_KUNNARI, calls);
                        referee->batting_players[i].run_of_honor_scored = 1;
                        // §8 (Kotiutuskilpailu): no tuplajuoksu — batter leaves 3rd immediately.
                        // §42 (normal play): if an overtaken runner already displaced this batter off 3rd while the
                        // ball was still in flight, retire them cleanly to the home side now that the
                        // run of honor is confirmed.
                        if (scoreboard->period >= 4) {
                            referee->batting_players[i].has_scored = 1;
                            referee->batting_players[i].current_safety_base = BASE_NONE;
                        } else if (referee->batting_players[i].current_safety_base != BASE_THIRD) {
                            referee->batting_players[i].has_scored = 1;
                        }
                    }
                    referee->batting_players[i].has_pending_run_of_honor = 0;
                }
            }

            end_period_if_decided(halfInningState, scoreboard, record);
        }
    }
    // Trigger 2: Catch Confirmed (Wounding Evaluation Finished)
    else if (referee->wounding_evaluation_finished) {
        // CATCH:
        // 1. Regular Pending Runs are VALID IF NOT WOUNDED (Runner beat the catch)
        // 2. Pending HRs are VOID (Batter is burnt/wounded by the catch)

        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            if (referee->batting_players[i].has_pending_run) {
                // Only award run if player was NOT wounded by the catch and has not already scored
                if (referee->batting_players[i].status < PLAYER_STATUS_WOUND_MARKED &&
                    !referee->batting_players[i].has_scored) {
                    // Award Regular Run
                    award_run(scoreboard, halfInningState, record, betweenPitchState, i, RUN_KIND_REGULAR, calls);

                    referee->batting_players[i].has_scored = 1;
                }
                referee->batting_players[i].has_pending_run = 0;
            }

            if (referee->batting_players[i].has_pending_run_of_honor) {
                // Void Run of Honor (Batter burnt)
                referee->batting_players[i].has_pending_run_of_honor = 0;
            }
        }

        end_period_if_decided(halfInningState, scoreboard, record);
    }
}

// §12(2)/(3), the batting-order clause. Pronounced every frame as a LEVEL, never latched: the referee
// re-states whether the order has run its course, and the verdict must never outlive the moment it
// describes.
//
// "…kun edellinen lyöjä on muuttunut LOPULLISESTI etenijäksi" (§27). In this engine's own vocabulary
// that sentence has an exact reading: the player who was at home when the pitch was released has lost
// their safety there. While they still hold home — set at the plate, or off and running but not yet
// resolved — the batting turn has not passed on, and `get_base_controller(BASE_HOME)` is the codebase's
// single source of truth for exactly that question (it is what `seat_batter` consults before seating
// anyone, so the referee and the seating path cannot disagree about whose turn it is).
//
// §19(1) / §35: while a foul reset is pending (FOUL_STATE_DETECTED), the hit is illegal — an
// arrival on it never concludes the batting turn, even if a short foul ball is returned home
// during the 2-second grace window. A 3rd-strike foul that creates the 3rd out still ends the
// half-inning immediately via outs >= 3; a <3-out 3rd-strike foul concludes once foul reset runs.
static void update_side_change_readiness(
    const MatchSession* game, const RefereeState* referee, HalfInningState* halfInningState,
    const Scoreboard* scoreboard
)
{
    if (scoreboard->period >= 4) return; // the homerun contest ends on its pair counter (§8)

    if (referee->foul_state != FOUL_STATE_NONE) {
        halfInningState->last_batter.turn_exhausted = 0;
        return;
    }

    const int turn_concluded = get_base_controller(game, referee, BASE_HOME) == -1;

    const int battingTeamIndex = get_batting_team_index(scoreboard);
    const int nextInOrder =
        scoreboard->teams[battingTeamIndex].batter_order[scoreboard->teams[battingTeamIndex].batter_order_index];

    // The batting-order clause on its own: who may still be seated. Settled, and asked wherever a
    // batter is chosen.
    halfInningState->last_batter.regular_order_spent = is_last_batter_turn_reached(
        halfInningState->last_batter.designated_index, halfInningState->last_batter.has_batted_again,
        halfInningState->runs_in_inning, nextInOrder, halfInningState->batter_turn == BATTER_TURN_REGULAR
    );

    // The side-change readiness: the same clause plus §12(3)'s "muuttuu lopullisesti etenijäksi".
    // Transient by nature, and read only by the inning-end verdict, which ANDs the ball being home
    // and the jokers being gone.
    halfInningState->last_batter.turn_exhausted = turn_concluded && halfInningState->last_batter.regular_order_spent;
}

// §24 Syöttöoikeus & §27 Lyöntijärjestys: once the active batter permanently becomes a runner (§18),
// revoke pitch rights (Home → Field Base → Home round-trip) and — if they were the in-turn regular —
// advance batter_order_index to the next regular in the cycle. Frozen once play_has_ended so a
// post-inning jog during the 200-tick grace window never steals the next inning's opener (§27).
static void update_batting_turn_and_pitch_rights(
    const MatchSession* game, const RefereeState* referee, HalfInningState* halfInningState, Scoreboard* scoreboard,
    int ballAtBase
)
{
    if (scoreboard->period >= 4) {
        halfInningState->pitch_rights = PITCH_RIGHTS_GRANTED;
        return;
    }

    if (referee->foul_state != FOUL_STATE_NONE || play_has_ended(referee)) {
        return;
    }

    const ActiveBatterTurn active_turn_now = active_batter_turn_now(game, referee, halfInningState);
    if (halfInningState->batter_turn != BATTER_TURN_NONE && active_turn_now == BATTER_TURN_NONE) {
        if (halfInningState->batter_turn == BATTER_TURN_REGULAR) {
            const int battingTeamIndex = get_batting_team_index(scoreboard);
            scoreboard->teams[battingTeamIndex].batter_order_index =
                (scoreboard->teams[battingTeamIndex].batter_order_index + 1) % PLAYERS_IN_TEAM;
        }
        halfInningState->batter_turn = BATTER_TURN_NONE;
        halfInningState->pitch_rights = PITCH_RIGHTS_NEED_HOME;
    } else if (active_turn_now != BATTER_TURN_NONE) {
        halfInningState->batter_turn = active_turn_now;
    }

    halfInningState->pitch_rights = advance_pitch_rights(halfInningState->pitch_rights, ballAtBase);
}

static void update_game_state_flags(const GameEvents* events, BetweenPitchState* betweenPitchState)
{
    // 6. Game State Flags

    // Persistent Catch State Management
    // When a catch is made, we lock it in.
    if (events->catch_made) {
        betweenPitchState->catch_has_been_made = 1;
    }

    // Batting Outcome Promotion
    // Transient events → sticky flag, same pattern as catch_made → catch_has_been_made
    if (events->ball_hit_by_bat) {
        betweenPitchState->bat_outcome = BAT_OUTCOME_HIT;
    }
    if (events->ball_missed_by_bat) {
        betweenPitchState->bat_outcome = BAT_OUTCOME_MISSED;
    }
}

// Per-pair clear for homerun contest next-pair transition.
// Called by the referee itself at DETECTED→RESETTING for next-pair.
// Clears per-pitch and per-pair state. Preserves outs, runs_in_inning (inning-level state).
static void clear_referee_for_pair_end(
    RefereeState* refereeState, HalfInningState* halfInningState, BetweenPitchState* betweenPitchState
)
{
    halfInningState->strikes = 0;
    halfInningState->balls = 0;
    halfInningState->batter_may_leave_home = 0;
    halfInningState->pitch_rights = PITCH_RIGHTS_GRANTED;
    halfInningState->batter_turn = BATTER_TURN_NONE;
    clear_delay_of_game_state(halfInningState);
    clear_between_pitch_state(betweenPitchState);
    refereeState->delay_free_walk_triggered = 0;
    refereeState->strikes_at_pitch_start = 0;
    refereeState->batter_order_index_at_pitch_start = 0;
    refereeState->batter_turn_at_pitch_start = BATTER_TURN_NONE;
    refereeState->wounding_evaluation_active = 0;
    refereeState->wounding_evaluation_finished = 0;
    refereeState->wounding_evaluation_timer = -1;
    refereeState->foul_state = FOUL_STATE_NONE;
    refereeState->foul_timer = -1;
    refereeState->homerun_pair_has_pitch = 0;

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        refereeState->batting_players[i].base_at_pitch_start = BASE_NONE;
        refereeState->batting_players[i].current_safety_base = BASE_NONE;
        refereeState->batting_players[i].status = PLAYER_STATUS_ACTIVE;
        refereeState->batting_players[i].has_scored = 0;
        refereeState->batting_players[i].run_of_honor_scored = 0;
        refereeState->batting_players[i].has_pending_run = 0;
        refereeState->batting_players[i].has_pending_run_of_honor = 0;
    }
}

// Full clear of ALL referee-owned state for a new inning.
// Called by the referee itself at DETECTED→RESETTING for end-of-inning.
// Clears everything EXCEPT end_of_inning_state/end_of_inning_timer (the active handshake signal).
static void clear_referee_for_inning_end(
    RefereeState* refereeState, HalfInningState* halfInningState, BetweenPitchState* betweenPitchState
)
{
    // HalfInningState (all referee-owned fields)
    halfInningState->outs = 0;
    halfInningState->strikes = 0;
    halfInningState->balls = 0;
    halfInningState->batter_may_leave_home = 0;
    halfInningState->pitch_rights = PITCH_RIGHTS_GRANTED;
    halfInningState->batter_turn = BATTER_TURN_NONE;
    halfInningState->runs_in_inning = 0;
    halfInningState->end_period = 0;
    halfInningState->jokers_left = JOKER_COUNT;
    clear_delay_of_game_state(halfInningState);
    halfInningState->last_batter = (LastBatterState){.designated_index = -1, .last_regular_index = -1};

    // BetweenPitchState
    clear_between_pitch_state(betweenPitchState);

    // Player tracking
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        refereeState->batting_players[i].base_at_pitch_start = BASE_NONE;
        refereeState->batting_players[i].current_safety_base = BASE_NONE;
        refereeState->batting_players[i].status = PLAYER_STATUS_ACTIVE;
        refereeState->batting_players[i].has_scored = 0;
        refereeState->batting_players[i].run_of_honor_scored = 0;
        refereeState->batting_players[i].has_pending_run = 0;
        refereeState->batting_players[i].has_pending_run_of_honor = 0;
    }

    // Referee internal state
    refereeState->strikes_at_pitch_start = 0;
    refereeState->batter_order_index_at_pitch_start = 0;
    refereeState->batter_turn_at_pitch_start = BATTER_TURN_NONE;
    refereeState->wounding_evaluation_active = 0;
    refereeState->wounding_evaluation_finished = 0;
    refereeState->wounding_evaluation_timer = -1;
    refereeState->homerun_pair_has_pitch = 0;
    refereeState->delay_free_walk_triggered = 0;

    // Sub-state machines (foul + next-pair are done if inning is ending)
    refereeState->foul_state = FOUL_STATE_NONE;
    refereeState->foul_timer = -1;
    refereeState->next_pair_state = HR_PAIR_STATE_NONE;
    refereeState->next_pair_timer = -1;
    // NOTE: end_of_inning_state and end_of_inning_timer are NOT cleared here.
    // They remain RESETTING/-1 for the two-frame handshake with consolidation.
}

void referee_reset_for_new_inning(RefereeState* ref, HalfInningState* his, BetweenPitchState* bps)
{
    initialize_referee_state(ref); // existing: clears all player tracking + state machines

    his->outs = 0;
    his->balls = 0;
    his->strikes = 0;
    his->batter_may_leave_home = 0;
    his->pitch_rights = PITCH_RIGHTS_GRANTED;
    his->batter_turn = BATTER_TURN_NONE;
    his->runs_in_inning = 0;
    his->end_period = 0;
    his->jokers_left = JOKER_COUNT;
    clear_delay_of_game_state(his);
    his->last_batter = (LastBatterState){.designated_index = -1, .last_regular_index = -1};

    clear_between_pitch_state(bps);
}

// A half-inning of the home-run contest starts from its first pair: the referee resets pair_index
// to 0 at every contest half-inning end (both side changes within a round and early bottom-half ends).
static void start_contest_half_inning_at_its_first_pair(HomeRunContestState* hrcs, const Scoreboard* scoreboard)
{
    if (scoreboard->period < 4) return;
    hrcs->pair_index = 0;
}

PeriodTransitionType
referee_predict_period_transition(const Scoreboard* scoreboard, const GameRecord* record, int* out_winner)
{
    if (out_winner != NULL) *out_winner = -1;
    if (scoreboard == NULL) return PERIOD_TRANSITION_NONE;

    const int battingTeamIndex = get_batting_team_index(scoreboard);
    const int catchingTeamIndex = (battingTeamIndex + 1) % 2;
    const int next_inning = scoreboard->inning + 1;
    const int runs[2] = {
        game_record_current_runs(record, scoreboard, 0), game_record_current_runs(record, scoreboard, 1)
    };
    const int first[2] = {game_record_completed_runs(record, 0, 0), game_record_completed_runs(record, 0, 1)};

    if (scoreboard->period == 0 &&
        (next_inning == scoreboard->half_innings_in_period ||
         (next_inning == scoreboard->half_innings_in_period - 1 && runs[catchingTeamIndex] > runs[battingTeamIndex]))) {
        return PERIOD_TRANSITION_INTER_PERIOD;
    }

    if (scoreboard->period == 1 &&
        (next_inning == scoreboard->half_innings_in_period * 2 ||
         (next_inning == scoreboard->half_innings_in_period * 2 - 1 &&
          (runs[catchingTeamIndex] > runs[battingTeamIndex] || (first[catchingTeamIndex] > first[battingTeamIndex] &&
                                                                runs[catchingTeamIndex] == runs[battingTeamIndex]))))) {
        const int t0p0 = first[0];
        const int t0p1 = runs[0];
        const int t1p0 = first[1];
        const int t1p1 = runs[1];
        if (t0p0 >= t1p0 && t0p1 >= t1p1 && (t0p0 != t1p0 || t0p1 != t1p1)) {
            if (out_winner != NULL) *out_winner = 0;
            return PERIOD_TRANSITION_GAME_OVER;
        }
        if (t0p0 <= t1p0 && t0p1 <= t1p1 && (t0p0 != t1p0 || t0p1 != t1p1)) {
            if (out_winner != NULL) *out_winner = 1;
            return PERIOD_TRANSITION_GAME_OVER;
        }
        return PERIOD_TRANSITION_SUPER_INNING;
    }

    if (scoreboard->period == 2 && next_inning == scoreboard->half_innings_in_period * 2 + 2) {
        if (runs[0] > runs[1]) {
            if (out_winner != NULL) *out_winner = 0;
            return PERIOD_TRANSITION_GAME_OVER;
        }
        if (runs[0] < runs[1]) {
            if (out_winner != NULL) *out_winner = 1;
            return PERIOD_TRANSITION_GAME_OVER;
        }
        return PERIOD_TRANSITION_HOMERUN_CONTEST;
    }

    if (scoreboard->period >= 4 && (next_inning % 2) == 0) {
        // Every earlier round was tied, so only the live round can decide the winner.
        if (runs[0] > runs[1]) {
            if (out_winner != NULL) *out_winner = 0;
            return PERIOD_TRANSITION_GAME_OVER;
        }
        if (runs[0] < runs[1]) {
            if (out_winner != NULL) *out_winner = 1;
            return PERIOD_TRANSITION_GAME_OVER;
        }
        return PERIOD_TRANSITION_HOMERUN_CONTEST;
    }

    return PERIOD_TRANSITION_NONE;
}

// Advance the scoreboard at end-of-inning and apply the transition decided by
// referee_predict_period_transition (single source of truth shared with dead-ball return planning).
// Called by referee at DETECTED→RESETTING time. Consolidation reads period_transition
// to know what menu/screen action to take.
static void advance_scoreboard_for_inning_end(RefereeState* refereeState, Scoreboard* scoreboard, GameRecord* record)
{
    int winner = -1;
    const PeriodTransitionType transition = referee_predict_period_transition(scoreboard, record, &winner);

    game_record_close_half_inning(record, scoreboard);
    if (transition != PERIOD_TRANSITION_NONE) game_record_finish_phase(record, scoreboard);
    scoreboard->inning++;
    refereeState->period_transition = transition;
    if (transition == PERIOD_TRANSITION_NONE) {
        return;
    }

    if (scoreboard->period == 0) {
        scoreboard->period = 1;
        if (scoreboard->inning == scoreboard->half_innings_in_period - 1) {
            scoreboard->inning++; // skip the last half-inning
        }
    } else if (scoreboard->period == 1) {
        if (transition == PERIOD_TRANSITION_SUPER_INNING) {
            scoreboard->period = 2;
        }
        if (scoreboard->inning == scoreboard->half_innings_in_period * 2 - 1) {
            scoreboard->inning++; // skip the last half-inning
        }
    } else if (scoreboard->period == 2) {
        if (transition == PERIOD_TRANSITION_HOMERUN_CONTEST) {
            scoreboard->period = 4;
        }
    } else if (scoreboard->period >= 4) {
        if (transition == PERIOD_TRANSITION_HOMERUN_CONTEST) {
            // §8: Next homerun contest round (4 -> 5 -> 6 ...; get_batting_team_index gives
            // extra rounds odd period parity so Round 1's tasoittava team continues in Round 2
            // and normal side switches hold from Round 3 onward).
            scoreboard->period += 1;
        }
    }

    if (transition == PERIOD_TRANSITION_GAME_OVER) {
        refereeState->period_transition_winner = winner;
    }
}

static int contest_participant_resolved(const RefereePlayerState* player)
{
    return player_has_reached_final_resolution(
        player->has_scored, player->status == PLAYER_STATUS_WOUNDED, player->status == PLAYER_STATUS_OUT, 0
    );
}

void update_referee(
    const MatchSession* game, const FieldPositions* fieldPositions, RefereeState* refereeState,
    HalfInningState* halfInningState, BetweenPitchState* betweenPitchState, Scoreboard* scoreboard,
    HomeRunContestState* homeRunContestState, GameRecord* record, RefereeCalls* calls
)
{
    // What the referee pronounces — OUT, STRIKE, RUN, and the verdicts it whistles — is an output of this tick,
    // like a sound, and never World state: nothing that decides the game may depend on whether somebody displayed
    // or heard it. It starts every tick empty, so "nothing announced yet" means "this tick", which is what the
    // foul-play announcement asks before it speaks.
    *calls = (RefereeCalls){0};
    refereeState->delay_free_walk_triggered = 0;

    // 0. Initialization Events (Milestone 17)
    update_initialization_events(game, refereeState, &game->events, betweenPitchState, halfInningState, scoreboard);

    // Latch whether a batter holds an active turn at the top of adjudication, so a same-tick §18
    // transition revokes §24 pitch rights and advances §27 regular order even without a warm-up frame.
    if (scoreboard->period < 4 && refereeState->foul_state == FOUL_STATE_NONE &&
        halfInningState->batter_turn == BATTER_TURN_NONE) {
        halfInningState->batter_turn = active_batter_turn_now(game, refereeState, halfInningState);
    }

    // 1. Where is the ball?
    int ballAtBase = get_ball_at_base_index(game, fieldPositions);

    // 2. Foul Play & Wounding Logic (Milestone 17)
    update_foul_play_logic(
        game, fieldPositions, refereeState, halfInningState, scoreboard, &game->events, betweenPitchState, calls
    );

    // If foul play reset is triggered, the physical world is out of sync with legal state.
    // We skip gameplay logic this frame, but we still run Flow Control (Gather-Decide-Act)
    int contest_walk_ended_pair = 0;
    if (refereeState->foul_state != FOUL_STATE_RESETTING) {
        // Mark that ball hit ground (after foul play check, so it can detect first bounce)
        if (game->events.ball_hit_ground) {
            betweenPitchState->has_ball_hit_ground = 1;
        }

        update_wounding_logic(game, refereeState, &game->events, betweenPitchState, calls);

        // 3. Safety Pipeline
        update_safety_status(game, refereeState, &calls->verdicts);
        // §39: resolve an accepted free walk BEFORE §33 force-outs so a 3rd-base runner accepting
        // a 2nd-väärä walk scores instead of being burned by the poised lukkari catching that ball.
        if (update_free_walk_resolution(
                refereeState, halfInningState, betweenPitchState, scoreboard, record, &game->free_walk, &game->events,
                calls
            )) {
            contest_walk_ended_pair = 1;
        }
        const int outs_before = halfInningState->outs;
        const int safety_stripped =
            update_force_outs(game, scoreboard, refereeState, halfInningState, ballAtBase, calls);
        update_tuplahaava_logic(game, scoreboard, refereeState, halfInningState, ballAtBase, calls);
        update_delay_of_game_logic(
            game, refereeState, halfInningState, ballAtBase, safety_stripped, halfInningState->outs > outs_before, calls
        );
        update_runs(game, refereeState, halfInningState, betweenPitchState, scoreboard, record, calls);

        // 3.5 Resolve Pending Runs (Milestone 17)
        resolve_pending_runs(refereeState, halfInningState, betweenPitchState, scoreboard, record, calls);

        // 4. Strikes & wrong-pitch resolutions (§8, §18(1), §23, §26, §28)
        update_strikes(refereeState, halfInningState, &game->events);
        update_pitch_resolution(game, refereeState, halfInningState, betweenPitchState, &game->events, calls);
        strip_home_safety_on_strike_three(refereeState, halfInningState);
        if (update_contest_three_wrong_pitches(
                game, refereeState, halfInningState, betweenPitchState, scoreboard, record, &game->events, calls
            )) {
            contest_walk_ended_pair = 1;
        }

        // 5. Game State Flags
        update_game_state_flags(&game->events, betweenPitchState);

        // 6. §24 / §27 — turn conclusion advances regular batter_order_index and revokes pitch rights.
        // Runs BEFORE §12 side-change readiness so §12(2) sees the newly advanced order on the same tick.
        update_batting_turn_and_pitch_rights(game, refereeState, halfInningState, scoreboard, ballAtBase);

        // 7. §12 — is the batting turn spent? Last, so it reads this frame's settled runs, outs, and order.
        update_side_change_readiness(game, refereeState, halfInningState, scoreboard);
    }

    // ========================================================================
    // PHASE A: GATHER (Read-only evaluation of flow rules)
    // ========================================================================
    int wants_pair_end = 0;

    if (scoreboard->period >= 4) {
        if (refereeState->next_pair_state == HR_PAIR_STATE_NONE) {
            if (contest_walk_ended_pair) {
                wants_pair_end = 1;
            } else if (refereeState->foul_state != FOUL_STATE_NONE) {
                // §29: a 3rd-strike foul burns the batter and ends the contest pair immediately;
                // a 1st- or 2nd-strike foul resets the same pair for its next strike, never ends it.
                if (refereeState->foul_state == FOUL_STATE_DETECTED && refereeState->strikes_at_pitch_start == 2) {
                    wants_pair_end = 1;
                }
            } else if (refereeState->homerun_pair_has_pitch) {
                int batterIndex = -1;
                int runnerIndex = -1;

                for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
                    if (refereeState->batting_players[i].base_at_pitch_start == BASE_HOME) {
                        batterIndex = i;
                    }
                    if (refereeState->batting_players[i].base_at_pitch_start == BASE_THIRD) {
                        runnerIndex = i;
                    }
                }

                const int ballHome = (ballAtBase == 0);
                BaseID batterBaseId = BASE_NONE;
                PlayerUnitState batterState = PLAYER_STATE_IDLE;

                if (batterIndex != -1) {
                    const int batter_pid = team_player_id(game->batting_team, batterIndex);
                    batterBaseId = game->players[batter_pid].batting.presence.base_id;
                    batterState = game->players[batter_pid].batting.presence.state;
                }

                int batterHasSafetyAtHome = 0;
                if (batterIndex != -1 && refereeState->batting_players[batterIndex].current_safety_base == BASE_HOME) {
                    batterHasSafetyAtHome = 1;
                }

                int batterAdvancingToThird = 0;
                if (batterIndex != -1 && batterBaseId == BASE_SECOND && batterState != PLAYER_STATE_ON_BASE) {
                    batterAdvancingToThird = 1;
                }

                const int runnerResolved =
                    runnerIndex != -1 && contest_participant_resolved(&refereeState->batting_players[runnerIndex]);
                const int batterResolved =
                    batterIndex != -1 && contest_participant_resolved(&refereeState->batting_players[batterIndex]);
                // §8/§21: once both outcomes are final, returning the ball is between pairs, not part of this play.
                // Otherwise keep the home-ball cutoff, including when it voids the runner's advance.
                const int settlesAtHome = ballHome && !batterAdvancingToThird &&
                                          (runnerResolved || !batterHasSafetyAtHome || runnerIndex == -1);
                if ((runnerResolved && batterResolved) || settlesAtHome) {
                    wants_pair_end = 1;
                }

                if (ballHome) {
                    int anyoneHasSafety = 0;
                    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
                        if (refereeState->batting_players[i].current_safety_base != BASE_NONE) {
                            anyoneHasSafety = 1;
                            break;
                        }
                    }
                    if (!anyoneHasSafety) wants_pair_end = 1;
                }
            }
        }
    }

    int wants_inning_end = 0;
    if (refereeState->end_of_inning_state == END_INNING_STATE_NONE) {
        if (scoreboard->period >= 4) {
            wants_inning_end =
                (halfInningState->end_period == 1) || (homeRunContestState->pair_index >= scoreboard->pair_count);
        } else {
            // §12. (1) three burns. (2)/(3) the batting order has run its course AND the ball is in
            // a home fielder's hands AND no jokers remain — all three conjuncts, as written. The
            // engine used to collapse this into "the phantom pool and the jokers are both spent".
            wants_inning_end =
                (halfInningState->outs >= 3) ||
                (halfInningState->last_batter.turn_exhausted && halfInningState->jokers_left == 0 && ballAtBase == 0) ||
                (halfInningState->end_period == 1);
        }
    }

    // ========================================================================
    // PHASE B: DECIDE (Priority & Upgrades)
    // ========================================================================

    // Upgrade 1: Uncatchable HR Pair OR Last Pair -> Inning End.
    // Only while no inning-end handshake is already running. Once one is, this pair end has already
    // been decided and acted on; re-deciding it every frame of the handshake advanced the pair counter
    // every frame with it, so a five-pair contest ended with a counter reading in the hundreds — past
    // the pair_count it is compared against in three other files.
    if (wants_pair_end && refereeState->end_of_inning_state == END_INNING_STATE_NONE) {
        int nextPairCounter = homeRunContestState->pair_index + 1;
        int pairsLeft = scoreboard->pair_count - nextPairCounter;

        int battingTeamIndex = get_batting_team_index(scoreboard);
        int catchingTeamIndex = (battingTeamIndex + 1) % 2;
        int battingRuns = game_record_current_runs(record, scoreboard, battingTeamIndex);
        int catchingRuns = game_record_current_runs(record, scoreboard, catchingTeamIndex);

        // If this is the last pair, or uncatchable, the inning ends directly
        if (nextPairCounter >= scoreboard->pair_count ||
            ((scoreboard->inning + 1) % 2 == 0 && pairsLeft * 2 + battingRuns < catchingRuns)) {
            wants_inning_end = 1;
            wants_pair_end = 0; // Subsumed
            // Increment the counter since we bypassed the pair state machine
            homeRunContestState->pair_index = nextPairCounter;
        }
    }

    // Mutual Exclusivity: Inning End > Pair End > Foul.
    // A higher-priority flow transition subsumes any lower-priority timer so two
    // reset state machines are never active at the same time.
    if (wants_inning_end || refereeState->end_of_inning_state != END_INNING_STATE_NONE) {
        wants_pair_end = 0;

        if (refereeState->next_pair_state != HR_PAIR_STATE_NONE) {
            refereeState->next_pair_state = HR_PAIR_STATE_NONE;
            refereeState->next_pair_timer = -1;
        }

        if (refereeState->foul_state != FOUL_STATE_NONE) {
            refereeState->foul_state = FOUL_STATE_NONE;
            refereeState->foul_timer = -1;
        }
    } else if (wants_pair_end || refereeState->next_pair_state != HR_PAIR_STATE_NONE) {
        if (refereeState->foul_state != FOUL_STATE_NONE) {
            refereeState->foul_state = FOUL_STATE_NONE;
            refereeState->foul_timer = -1;
        }
    }

    // ========================================================================
    // PHASE C: ACT (State Machine Updates)
    // ========================================================================

    // 6. Homerun Contest Pair State Machine
    if (scoreboard->period >= 4) {
        HomeRunPairState currentState = refereeState->next_pair_state;

        if (currentState == HR_PAIR_STATE_NONE) {
            if (wants_pair_end) {
                refereeState->next_pair_state = HR_PAIR_STATE_DETECTED;
                refereeState->next_pair_timer = 0;

                // Milestone 18: Referee applies rule logic immediately at DETECTED
                homeRunContestState->pair_index++;

                if (refereeState->end_of_inning_state == END_INNING_STATE_NONE &&
                    calls->announcement != EVENT_RUN_SCORED && calls->announcement != EVENT_TWO_RUNS_SCORED) {
                    calls->verdicts.next_pair = true;
                    calls->announcement = EVENT_NEXT_PAIR;
                }
            }
        } else if (currentState == HR_PAIR_STATE_DETECTED) {
            refereeState->next_pair_timer++;
            const int ready_to_reset = (game->return_play.kind == RETURN_CONTEST_PAIR)
                                           ? game->return_play.finished
                                           : (refereeState->next_pair_timer > 200);
            if (ready_to_reset) {
                refereeState->next_pair_state = HR_PAIR_STATE_RESETTING;
                refereeState->next_pair_timer = -1;

                // Per-pair legal state cleanup
                clear_referee_for_pair_end(refereeState, halfInningState, betweenPitchState);
            }
        } else if (currentState == HR_PAIR_STATE_RESETTING) {
            // Handled by referee_finalize (post-consolidation stage).
            // Nothing to do here — consolidation is performing the physical reset this frame.
        }
    }

    // 7. End of Inning State Machine
    EndOfInningTransitionState endState = refereeState->end_of_inning_state;

    if (endState == END_INNING_STATE_NONE) {
        if (wants_inning_end) {
            refereeState->end_of_inning_state = END_INNING_STATE_DETECTED;
            refereeState->end_of_inning_timer = 0;
            const int run_announced =
                (calls->announcement == EVENT_RUN_SCORED || calls->announcement == EVENT_TWO_RUNS_SCORED);
            const int match_over =
                referee_predict_period_transition(scoreboard, record, NULL) == PERIOD_TRANSITION_GAME_OVER;
            calls->verdicts.half_inning_over = true;
            calls->verdicts.match_over = match_over;
            if (run_announced && halfInningState->end_period == 1) {
                calls->verdicts.decisive_run = true;
                calls->announcement = EVENT_DECISIVE_RUN;
            } else if (!run_announced) {
                calls->announcement = match_over ? EVENT_MATCH_ENDING : EVENT_INNING_ENDING;
            }
        }
    } else if (endState == END_INNING_STATE_DETECTED) {
        refereeState->end_of_inning_timer++;
        const int has_return =
            (game->return_play.kind == RETURN_SIDE_CHANGE || return_closes_phase(game->return_play.kind));
        const int ready_to_reset = has_return ? game->return_play.finished : (refereeState->end_of_inning_timer > 200);
        if (ready_to_reset) {
            refereeState->end_of_inning_state = END_INNING_STATE_RESETTING;
            refereeState->end_of_inning_timer = -1;
            clear_referee_for_inning_end(refereeState, halfInningState, betweenPitchState);
            advance_scoreboard_for_inning_end(refereeState, scoreboard, record);
            start_contest_half_inning_at_its_first_pair(homeRunContestState, scoreboard);
        }
    } else if (endState == END_INNING_STATE_RESETTING) {
        // Handled by referee_finalize (post-consolidation stage).
        // Nothing to do here — consolidation is performing the physical reset this frame.
    }
}

// ============================================================================
// Referee Finalize (Post-Consolidation Stage)
//
// Runs AFTER consolidation has performed any physical resets.
// Handles RESETTING→NONE transitions: clears state machine flags and scans the
// newly-reset physical world to establish legal tracking for the next cycle.
//
// This eliminates the old one-frame delay where RESETTING→NONE was processed at
// the TOP of update_referee in the NEXT frame.
// ============================================================================

void referee_finalize(const MatchSession* game, RefereeState* refereeState, BetweenPitchState* betweenPitchState)
{
    refereeState->delay_free_walk_triggered = 0;

    // Foul play: RESETTING → NONE
    if (refereeState->foul_state == FOUL_STATE_RESETTING) {
        refereeState->foul_state = FOUL_STATE_NONE;
        clear_between_pitch_state(betweenPitchState);
    }

    // HR pair: RESETTING → NONE + scan physical world for new pair
    if (refereeState->next_pair_state == HR_PAIR_STATE_RESETTING) {
        refereeState->next_pair_state = HR_PAIR_STATE_NONE;

        const int bat_base = team_player_begin(game->batting_team);
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (game->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                refereeState->batting_players[slot].base_at_pitch_start = BASE_HOME;
                refereeState->batting_players[slot].current_safety_base = BASE_HOME;
            } else if (game->players[pid].batting.presence.state == PLAYER_STATE_ON_BASE &&
                       game->players[pid].batting.presence.base_id == BASE_THIRD) {
                refereeState->batting_players[slot].base_at_pitch_start = BASE_THIRD;
                refereeState->batting_players[slot].current_safety_base = BASE_THIRD;
            }
        }
    }

    // End of inning: RESETTING → NONE + scan physical world for new players
    if (refereeState->end_of_inning_state == END_INNING_STATE_RESETTING) {
        refereeState->end_of_inning_state = END_INNING_STATE_NONE;
        refereeState->period_transition = PERIOD_TRANSITION_NONE;

        const int bat_base = team_player_begin(game->batting_team);
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (game->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                refereeState->batting_players[slot].current_safety_base = BASE_HOME;
            } else if (game->players[pid].batting.presence.state == PLAYER_STATE_ON_BASE &&
                       game->players[pid].batting.presence.base_id != BASE_NONE) {
                refereeState->batting_players[slot].current_safety_base = game->players[pid].batting.presence.base_id;
            }
        }
    }
}

void initialize_referee(const MatchSession* game, const Scoreboard* scoreboard, RefereeState* referee)
{

    // Full reset first
    initialize_referee_state(referee);

    const int bat_base = team_player_begin(game->batting_team);

    // Scan physical world and initialize safety based on player positions
    if (scoreboard->period >= 4) {
        // Homerun Contest (period >= 4): scan for batter at HOME, runner at THIRD
        // Reset homerun pair pitch tracking
        referee->homerun_pair_has_pitch = 0;

        // Initialize Legal State for Batter/Runner based on Physical World
        // base_at_pitch_start will be set on pitch_released
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            if (game->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                referee->batting_players[slot].current_safety_base = BASE_HOME;
            } else if (game->players[pid].batting.presence.state == PLAYER_STATE_ON_BASE &&
                       game->players[pid].batting.presence.base_id == BASE_THIRD) {
                referee->batting_players[slot].current_safety_base = BASE_THIRD;
            }
        }
    } else {
        // Normal games: scan for ANY players that are already positioned
        // This handles both: (1) real game initialization, (2) test fixtures
        // base_at_pitch_start will be set on pitch_released
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            const int pid = bat_base + slot;
            PlayerUnitState state = game->players[pid].batting.presence.state;
            BaseID base = game->players[pid].batting.presence.base_id;

            if (state == PLAYER_STATE_AT_BAT && base == BASE_HOME) {
                referee->batting_players[slot].current_safety_base = BASE_HOME;
            } else if (state == PLAYER_STATE_ON_BASE && base != BASE_NONE) {
                referee->batting_players[slot].current_safety_base = base;
            } else if (state == PLAYER_STATE_RUNNING && base != BASE_NONE) {
                // Runner between bases - has left their starting base
                referee->batting_players[slot].current_safety_base = BASE_NONE;
            }
        }
    }
}

static void initialize_referee_state(RefereeState* referee)
{
    int i;
    for (i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        referee->batting_players[i].base_at_pitch_start = BASE_NONE;
        referee->batting_players[i].current_safety_base = BASE_NONE;
        referee->batting_players[i].status = PLAYER_STATUS_ACTIVE;
        referee->batting_players[i].has_scored = 0;
        referee->batting_players[i].run_of_honor_scored = 0;
        referee->batting_players[i].has_pending_run = 0;
        referee->batting_players[i].has_pending_run_of_honor = 0;
    }
    referee->strikes_at_pitch_start = 0;
    referee->batter_order_index_at_pitch_start = 0;
    referee->batter_turn_at_pitch_start = BATTER_TURN_NONE;
    referee->wounding_evaluation_active = 0;
    referee->wounding_evaluation_finished = 0;
    referee->wounding_evaluation_timer = -1;

    referee->foul_state = FOUL_STATE_NONE;
    referee->foul_timer = -1;
    referee->next_pair_state = HR_PAIR_STATE_NONE;
    referee->next_pair_timer = -1;
    referee->end_of_inning_state = END_INNING_STATE_NONE;
    referee->end_of_inning_timer = -1;
    referee->period_transition = PERIOD_TRANSITION_NONE;
    referee->period_transition_winner = -1;
    referee->homerun_pair_has_pitch = 0;
    referee->delay_free_walk_triggered = 0;
}
