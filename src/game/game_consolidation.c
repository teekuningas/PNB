#include "game_consolidation.h"
#include "tick_outputs.h"
#include "field.h"
#include "team_data.h"
#include "rules_state.h"
#include "world.h"
#include "player_motion.h"
#include "runner_paths.h"
#include "base_logic.h"
#include "base_control.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_side_change.h"
#include "rules_pure/rules_strikes.h"
#include "game_reset.h"
#include "referee.h"
#include "return_play.h"

// ===============================================================================================
// FORWARD DECLARATIONS
// ===============================================================================================

static FreeWalkEntitlement determine_free_walk_entitlement(
    const MatchSession* match, const HalfInningState* his, const RefereeState* referee, const Scoreboard* scoreboard,
    int balls, bool off_field_pitch
);
static FreeWalkEntitlement determine_contest_free_walk_entitlement(const MatchSession* match, int balls);
static int enforce_legal_state(
    MatchSession* match, const FieldPositions* field_positions, const RefereeState* referee,
    const BetweenPitchState* bps, const Scoreboard* scoreboard
);
static int handle_foul_play_reset(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, ConsolidationOutput* output
);
static void update_game_flow(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, int ball_pitch_resolved
);

static void check_next_batter_decision(MatchSession* match, const GameRulesState* rules);
static void
apply_batter_becomes_runner(MatchSession* match, const FieldPositions* field_positions, const HalfInningState* his);
static void handle_free_walk_offers(
    MatchSession* match, const FieldPositions* field_positions, const HalfInningState* his, const RefereeState* referee,
    const Scoreboard* scoreboard, int ball_pitch_resolved
);
static int check_end_of_inning(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data,
    GameConclusion* game_conclusion, const GameRulesState* rules, ConsolidationOutput* output
);
static int check_field_entrance(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data, const GameRulesState* rules,
    ConsolidationOutput* output
);
static int check_next_pair(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, ConsolidationOutput* output
);
static void populate_game_conclusion(
    GameConclusion* game_conclusion, const Scoreboard* scoreboard, const GameRecord* record, int winner
);

// ===============================================================================================
// PUBLIC API
// ===============================================================================================

void consolidation_update(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data,
    GameConclusion* game_conclusion, const GameRulesState* rules, ConsolidationOutput* output
)
{
    const RefereeState* referee = &rules->referee;
    const BetweenPitchState* bps = &rules->between_pitch;

    // Initialize output
    output->request_screen_change = 0;
    output->target_screen = SCREEN_GAME;
    output->period_transition = PERIOD_TRANSITION_NONE;
    output->period_break_skipped = false;
    output->world_reset = 0;
    output->return_completed_smoothly = 0;

    // 0. Check for Physical Resets FIRST (these reset the world)
    // If any reset happens, abort all further processing for this frame

    // Both teams out on the field: the half-inning they walked into is built again, from the kaari it rolled.
    if (check_field_entrance(match, field_positions, team_data, rules, output)) {
        return;
    }

    // Check for end-of-inning reset
    if (check_end_of_inning(match, field_positions, team_data, game_conclusion, rules, output)) {
        return;
    }

    // Check for next pair reset (homerun contest)
    if (check_next_pair(match, field_positions, rules, output)) {
        return;
    }

    // Check for foul play (out of bounds) reset
    if (handle_foul_play_reset(match, field_positions, rules, output)) {
        return;
    }

    // 0b. If a dead-ball return is already underway, suppress live enforcement/offers until it finishes.
    if (match->return_play.kind != RETURN_NONE) {
        return;
    }

    // 1. State Enforcement (The Enforcer)
    // Reconcile physical entities and pitch flight with this tick's referee verdicts FIRST, so
    // downstream flow decisions (and any return beginning on this tick) inspect an already-consistent world.
    int ball_pitch_resolved = enforce_legal_state(match, field_positions, referee, bps, &rules->scoreboard);

    // Start a dead-ball return on the exact tick the referee enters DETECTED (after enforcing this tick's
    // terminal OUT/SCORED/WOUNDED verdicts, and before raising any new batting offers).
    return_play_begin_if_needed(match, field_positions, rules);
    if (match->return_play.kind != RETURN_NONE) {
        return;
    }

    // 2. Game Flow Analysis (The Game Master)
    // Opens/closes batting offers and forces §18(1) runs against the reconciled world.
    update_game_flow(match, field_positions, rules, ball_pitch_resolved);
}

// ===============================================================================================
// INTERNAL: PHYSICAL ENFORCEMENT (formerly reconcileLegalAndPhysicalState)
// ===============================================================================================

// The pitch came down unhit. The release sent every base runner told to go before it, so whoever still has an order
// was given it in the flight, to go on the hit: there was none, and his arm lapses while any standing lead remains.
static void lapse_orders_given_in_flight(MatchSession* match)
{
    for (BaseID base = BASE_FIRST; base < BASE_COUNT; base++) {
        match->runner_commitments.armed[base] = 0;
    }
}

static int enforce_legal_state(
    MatchSession* match, const FieldPositions* field_positions, const RefereeState* referee,
    const BetweenPitchState* bps, const Scoreboard* scoreboard
)
{
    const int bat_base = team_player_begin(match->batting_team);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int pid = bat_base + slot;
        // 1. React to OUT
        if (referee->batting_players[slot].status == PLAYER_STATUS_OUT) {
            if (match->players[pid].batting.presence.state != PLAYER_STATE_OUT) {
                if (match->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                    match->at_bat.cycle = BATTING_CYCLE_CLOSED;
                }
                match->players[pid].batting.presence.state = PLAYER_STATE_OUT;
                match->players[pid].batting.presence.base_id = BASE_NONE;
                match->players[pid].path.lead_metres = 0.0f;
                move_player_out(match->players, field_positions, pid);
            }
        }

        // 2. React to SCORE
        if (referee->batting_players[slot].has_scored &&
            match->players[pid].batting.presence.state != PLAYER_STATE_SCORED) {
            if (match->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                match->at_bat.cycle = BATTING_CYCLE_CLOSED;
            }
            BaseID scored_from = match->players[pid].batting.presence.base_id;
            match->players[pid].batting.presence.state = PLAYER_STATE_SCORED;
            match->players[pid].batting.presence.base_id = BASE_NONE;
            match->players[pid].path.lead_metres = 0.0f;
            move_scored_player_home(match->players, field_positions, pid, scored_from);
        }

        // 3. React to WOUNDED
        if (referee->batting_players[slot].status == PLAYER_STATUS_WOUNDED) {
            if (match->players[pid].batting.presence.state != PLAYER_STATE_WOUNDED) {
                if (match->players[pid].batting.presence.state == PLAYER_STATE_AT_BAT) {
                    match->at_bat.cycle = BATTING_CYCLE_CLOSED;
                }
                match->players[pid].batting.presence.state = PLAYER_STATE_WOUNDED;
                match->players[pid].batting.presence.base_id = BASE_NONE;
                match->players[pid].path.lead_metres = 0.0f;
                move_player_out(match->players, field_positions, pid);
            }
        }

        // 4. React to displacement (Panic Run)
        // Redirect any non-terminal player physically on, leading off, or retreating toward a safe
        // haven where they no longer hold safety — including strike-3 batters (§18(1)) and
        // WOUND_PENDING runners/batters (§36), while preserving WOUND_PENDING_DOUBLE (which keeps
        // source safety) and §42-displaced pending run-of-honor batters.
        int isRetreating =
            (match->players[pid].batting.presence.state == PLAYER_STATE_RUNNING &&
             match->players[pid].path.going_forward == 0 &&
             base_is_safe_haven(match->players[pid].batting.presence.base_id) &&
             referee->batting_players[slot].status != PLAYER_STATUS_WOUNDED &&
             referee->batting_players[slot].status != PLAYER_STATUS_OUT);
        if (match->players[pid].batting.presence.state == PLAYER_STATE_ON_BASE ||
            match->players[pid].batting.presence.state == PLAYER_STATE_LEADING || isRetreating) {
            BaseID physBase = match->players[pid].batting.presence.base_id;
            if (referee->batting_players[slot].current_safety_base != physBase) {
                int isWounded = (referee->batting_players[slot].status == PLAYER_STATUS_WOUNDED);
                int waitingPendingHonor = referee->batting_players[slot].has_pending_run_of_honor;

                if (!isWounded && !waitingPendingHonor) {
                    // Player is physically at (or retreating to) a base where they legally have no safety.
                    // They must run forward.
                    run_to_next_base(match, field_positions, pid, physBase);
                    // Only a §26 walk puts a runner's safety ahead of his body: one accepted while he was
                    // still on his way. Having touched this base (§39), he walks on, still protected.
                    if (base_cmp(referee->batting_players[slot].current_safety_base, physBase) > 0) {
                        match->players[pid].batting.presence.state = PLAYER_STATE_ADVANCING_FREELY;
                    }
                }
            }
        }
    }

    // 5. React to Pitch Resolution
    int ball_pitch_resolved = 0;
    if (bps->pitch_result != PITCH_RESULT_NONE && match->ball.pitch_in_flight) {
        match->ball.pitch_in_flight = 0;
        lapse_orders_given_in_flight(match);
        // A BALL asks §26 / §8's free-walk question afresh in update_game_flow on this same tick.
        if (bps->pitch_result == PITCH_RESULT_BALL) {
            ball_pitch_resolved = 1;
        }
    }

    // Once a half-inning or contest pair has ended, no further pitch may begin during the grace
    // window before reset. Close any ready/awaiting cycle immediately, while letting an
    // in-progress swing (FACING_PITCH) finish its follow-through and walk back to ready stance
    // rather than freezing mid-swing (batter_stands_ready is already false during FACING_PITCH).
    if ((referee->end_of_inning_state != END_INNING_STATE_NONE ||
         (scoreboard->period >= 4 && referee->next_pair_state != HR_PAIR_STATE_NONE)) &&
        match->at_bat.cycle != BATTING_CYCLE_FACING_PITCH) {
        match->at_bat.cycle = BATTING_CYCLE_CLOSED;
    }

    return ball_pitch_resolved;
}

// ===============================================================================================
// INTERNAL: FOUL PLAY RESET
// ===============================================================================================

static int handle_foul_play_reset(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, ConsolidationOutput* output
)
{
    // Check if Referee has triggered the reset state
    if (rules->referee.foul_state == FOUL_STATE_RESETTING) {
        const bool smooth = (match->return_play.kind != RETURN_NONE && !match->return_play.skip_requested);
        reset_for_foul_play(match, field_positions, rules);
        output->world_reset = 1;
        output->return_completed_smoothly = smooth;

        // Note: Referee will transition state to NONE in referee_finalize
        return 1; // Signal that we reset
    }
    return 0; // No reset
}

// Formerly applyFoulPlayReset in game_setup.c
// Now handled by game_reset.c: reset_for_foul_play

// ===============================================================================================
// INTERNAL: GAME FLOW (formerly game_analysis)
// ===============================================================================================

static void update_game_flow(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, int ball_pitch_resolved
)
{
    check_next_batter_decision(match, rules);

    // §18(1) holds in every mode: a batter who has received his three correct pitches is permanently a
    // runner, whatever else is being played. The homerun contest used to be exempt from this along with
    // the free walks, and that exemption was bug #8 — nothing closed the batting turn, so the lukkari
    // pitched a fourth time to a batter who had none left.
    apply_batter_becomes_runner(match, field_positions, &rules->half_inning);

    // §26 (normal play) and §8 (home-run contest: 2nd wrong pitch offers a free walk to the 3rd-base
    // runner; 3rd wrong pitch awards 2 runs directly in the referee with no offer).
    handle_free_walk_offers(
        match, field_positions, &rules->half_inning, &rules->referee, &rules->scoreboard, ball_pitch_resolved
    );
}

static void check_next_batter_decision(MatchSession* match, const GameRulesState* rules)
{
    const RefereeState* referee = &rules->referee;
    const BetweenPitchState* bps = &rules->between_pitch;
    const Scoreboard* scoreboard = &rules->scoreboard;

    // Cancel pending batter request if inning is ending, a batter is at the plate, or the previous
    // batter still holds BASE_HOME safety (§27: next batter enters only once the previous batter
    // has permanently become a runner).
    if (referee->end_of_inning_state != END_INNING_STATE_NONE || get_active_batter_index(match) != -1 ||
        get_base_controller(match, referee, BASE_HOME) != -1) {
        match->offers.batter_seat = 0;
        return;
    }

    // so this function's idea is to make progress in selecting a new batter if old one's gone.
    // so this will be called only once when possible.
    const HalfInningState* his = &rules->half_inning;

    if (scoreboard->period < 4 && get_active_batter_index(match) == -1 &&
        get_base_controller(match, referee, BASE_HOME) == -1 && match->offers.batter_seat == 0 &&
        referee->end_of_inning_state == END_INNING_STATE_NONE) {
        // §12: the batting order is a cycle, so there is always a next regular batter — until the
        // order comes round to the designated last batter, after which only an unused joker can
        // extend the turn. When neither is available there is nothing to ASK: the referee ends the
        // half-inning as soon as the ball is in a home fielder's hands, which is the rule's own
        // third conjunct.
        //
        // This raises the QUESTION and no longer carries an answer with it. There used to be an
        // engine-side "offer" here — a cursor a producer nudged along and the engine had to keep
        // legal, including withdrawing it when a run re-designated the last batter under a decision
        // already on the table. It is gone: a producer names the player it wants and the INGEST gate
        // asks §27/§12/§7 at the moment of seating, which is the moment the choice is actually made.
        // An answer that cannot go stale needs nobody to withdraw it.
        //
        // It asks `regular_order_spent`, NOT `turn_exhausted`. The difference is the whole point: this
        // prompt fires when nobody is standing at the plate, and the batter who just set off keeps
        // safety at home for a while yet (measured: 54 frames). `turn_exhausted` includes that, so
        // asked here it still reads 0 — which is why the question of WHO belongs at the seating and
        // not here (bug #9).
        // Asked of the candidate list itself, which is the same function the gate refuses with and
        // the client offers from. It used to be `regular_order_spent == 0 || jokers_left > 0`, which is
        // the same rule read a second way — and the two can disagree, because jokers_left and the
        // per-player joker statuses are reset by different owners at different moments (see the
        // period-boundary window the state validator tolerates). Reading the list makes a prompt
        // nobody could answer unraisable rather than merely unlikely.
        int candidates[BATTER_CANDIDATE_MAX];
        if (list_batter_candidates(match, scoreboard, his, candidates) > 0) {
            // have to check that there is only three players in the field too and that it is not a out of bounds
            // situation.
            if (count_active_batting_players(match) < BASE_COUNT && referee->foul_state == FOUL_STATE_NONE) {
                // also we cannot know yet if it will be out of position situation so we have to wait that the ball will
                // land in some way.
                if (bps->has_ball_hit_ground == 1 || bps->catch_has_been_made == 1) {
                    // if that happens we can now start.
                    // a controller may now name a batter, and the gate will let it through
                    match->offers.batter_seat = 1;
                }
            }
        }
    }
}

// §18(1): the batter who has spent his three correct pitches has permanently become a runner. He is no
// longer in the batting turn and no longer safe at home, so he sets off for first — where the outside
// team may burn him at once, exactly as the rule's own note says.
static void
apply_batter_becomes_runner(MatchSession* match, const FieldPositions* field_positions, const HalfInningState* his)
{
    if (batter_has_become_runner_permanently(his->strikes)) {
        // Referee has already stripped BASE_HOME safety (so get_base_controller(BASE_HOME) == -1);
        // locate the physical AT_BAT player and send them toward first base.
        int index = get_active_batter_index(match);
        if (index != -1) {
            run_to_next_base(match, field_positions, index, BASE_HOME);
        }
    }
}

// §26: "Jos pallo putoaa väärässä syötössä varsinaisen pelialueen ulkopuolelle, saa kärkietenijä
// aina vapaataivaloikeuden. Kotipesän suoja-alue ja etukaari kentän rajojen ulkopuolelta eivät kuulu
// varsinaiseen pelialueeseen." Home base itself (HOME_RADIUS) and the fair field are in-area;
// kotipesän suoja-alue (between HOME_RADIUS and HOME_SAFETY_RADIUS) and anything further out are not.
static bool pitch_landed_outside_playing_area(const MatchSession* match, const FieldPositions* field_positions)
{
    if (!is_ball_out_of_bounds(&match->ball, field_positions)) return false;
    const float dx = match->ball.location.x - field_positions->pitch_plate.x;
    const float dz = match->ball.location.z - HOME_LINE_Z;
    const bool inside_home = (dx * dx + dz * dz <= HOME_RADIUS * HOME_RADIUS) && match->ball.location.z >= HOME_LINE_Z;
    return !inside_home;
}

static void handle_free_walk_offers(
    MatchSession* match, const FieldPositions* field_positions, const HalfInningState* his, const RefereeState* referee,
    const Scoreboard* scoreboard, int ball_pitch_resolved
)
{
    const int play_ended =
        (referee->end_of_inning_state != END_INNING_STATE_NONE ||
         (scoreboard->period >= 4 && referee->next_pair_state != HR_PAIR_STATE_NONE));

    // §26 / §8 / §22 entitlement is evaluated on the exact tick a BALL resolves or a post-warning
    // §22 delay-of-game throw completes, against the physical world enforce_legal_state has already
    // reconciled with this tick's verdicts. If the entitled player later advances on their own, the
    // recorded base stays what the walk entitled them from.
    const int delay_walk = referee->delay_free_walk_triggered != 0;
    if (ball_pitch_resolved || delay_walk) {
        if (play_ended) {
            match->free_walk = (FreeWalkEntitlement){.runner = -1, .from = BASE_NONE, .to = BASE_NONE};
        } else if (scoreboard->period >= 4) {
            match->free_walk = determine_contest_free_walk_entitlement(match, delay_walk ? 2 : his->balls);
        } else {
            const bool off_field =
                ball_pitch_resolved && !delay_walk && pitch_landed_outside_playing_area(match, field_positions);
            match->free_walk = determine_free_walk_entitlement(
                match, his, referee, scoreboard, delay_walk ? 2 : his->balls, off_field
            );
        }
        match->offers.free_walk = (match->free_walk.runner != -1);
    } else if (match->offers.free_walk == 1) {
        // Withdraw the open offer if the entitled runner leaves play (out, wounded, scored, or idle),
        // already reaches the target base safely on their own (so accepting would do nothing), or if
        // the half-inning / contest pair has ended. No -1 guard: an open offer always names a real
        // player, asserted by state_validator.
        const PlayerUnitState state = match->players[match->free_walk.runner].batting.presence.state;
        const BaseID target = match->free_walk.to;
        const int already_safe_at_target =
            target != BASE_NONE &&
            base_cmp(referee->batting_players[player_slot(match->free_walk.runner)].current_safety_base, target) >= 0;
        if (state == PLAYER_STATE_WOUNDED || state == PLAYER_STATE_OUT || state == PLAYER_STATE_SCORED ||
            state == PLAYER_STATE_IDLE || already_safe_at_target || play_ended) {
            match->offers.free_walk = 0;
        }
    }
}

static int check_end_of_inning(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data,
    GameConclusion* game_conclusion, const GameRulesState* rules, ConsolidationOutput* output
)
{
    const RefereeState* referee = &rules->referee;
    const Scoreboard* scoreboard = &rules->scoreboard;

    // Scoreboard advancement and period logic handled by referee at DETECTED→RESETTING.
    // We only react when Referee signals RESETTING: perform physical reset + menu routing.

    if (referee->end_of_inning_state != END_INNING_STATE_RESETTING) {
        return 0;
    }

    PeriodTransitionType transition = referee->period_transition;

    if (transition == PERIOD_TRANSITION_NONE) {
        // Normal next-inning within same period — just reset physical world
        const bool smooth = (match->return_play.kind != RETURN_NONE && !match->return_play.skip_requested);
        reset_for_new_half_inning(match, field_positions, team_data, rules);
        output->world_reset = 1;
        output->return_completed_smoothly = smooth;
    } else {
        // Period transition — the session routes to the menu this transition calls for
        if (transition == PERIOD_TRANSITION_GAME_OVER) {
            populate_game_conclusion(game_conclusion, scoreboard, &rules->record, referee->period_transition_winner);
        }
        output->period_break_skipped =
            match->return_play.kind == RETURN_BREAK_EXIT && match->return_play.skip_requested;
        return_play_arrive(match, field_positions);
        output->period_transition = transition;
        output->request_screen_change = 1;
        output->target_screen = SCREEN_MAIN_MENU;
    }

    return 1; // Signal that we handled end-of-inning
}

static int check_field_entrance(
    MatchSession* match, const FieldPositions* field_positions, const TeamData* team_data, const GameRulesState* rules,
    ConsolidationOutput* output
)
{
    if (match->return_play.kind != RETURN_ENTRANCE || !match->return_play.finished) {
        return 0;
    }
    const bool smooth = !match->return_play.skip_requested;
    reset_for_new_half_inning(match, field_positions, team_data, rules);
    output->world_reset = 1;
    output->return_completed_smoothly = smooth;
    // Every mode starts a match with its half-inning counter at 0, and it only grows: while it reads 0, no half-inning
    // has been played, and this entry begins the match.
    output->field_entered = (rules->scoreboard.inning == 0) ? FIELD_ENTRY_MATCH_BEGINS : FIELD_ENTRY_PLAY_RESUMES;
    return 1;
}

static int check_next_pair(
    MatchSession* match, const FieldPositions* field_positions, const GameRulesState* rules, ConsolidationOutput* output
)
{
    const Scoreboard* scoreboard = &rules->scoreboard;

    if (scoreboard->period >= 4) {

        // Milestone 17.5: Timer and logic moved to Referee (State Machine).
        // We only react when Referee signals RESETTING (State 2).

        HomeRunPairState currentState = rules->referee.next_pair_state;

        if (currentState == HR_PAIR_STATE_RESETTING) {

            // if equality holds, ending of inning will load the settings.
            if (rules->homerun_contest.pair_index != scoreboard->pair_count) {
                // Physical Reset for Next Pair
                const bool smooth = (match->return_play.kind != RETURN_NONE && !match->return_play.skip_requested);
                reset_for_next_pair(match, field_positions, scoreboard, &rules->homerun_contest);
                output->world_reset = 1;
                output->return_completed_smoothly = smooth;
            }
            return 1; // Signal that we reset
        }
    }
    return 0; // No reset
}

static void populate_game_conclusion(
    GameConclusion* game_conclusion, const Scoreboard* scoreboard, const GameRecord* record, int winner
)
{
    game_conclusion->record = *record;
    game_conclusion->winner = winner;
    game_conclusion->team_ids[0] = scoreboard->teams[0].value - 1;
    game_conclusion->team_ids[1] = scoreboard->teams[1].value - 1;
    game_conclusion->final_period = scoreboard->period;
    game_conclusion->standalone_contest = (scoreboard->mode == GAME_MODE_HOMERUN_CONTEST) ? 1 : 0;
}

// §26 — decide who is entitled to a free walk on this wrong pitch.
//
// Candidates are active batting-team players on a playable base (BASE_HOME..BASE_THIRD; BASE_NONE and
// BASE_HOME_SCORED are excluded). A batter who legally broke off home under §32 (PLAYER_STATE_RUNNING
// with base_id == BASE_HOME) is a valid candidate — get_active_batter_index only finds AT_BAT, while
// state_validator separately forbids a settled PLAYER_STATE_ON_BASE at BASE_HOME.
//
// A runner advancing on an accepted walk is placed on the walk's end base (§39), not where his body is.
// Lead runner wins (highest base, tie-broken by base_at_pitch_start, then off-plate ahead of
// AT_BAT at home). Under §26:
//   - empty field (lead candidate at BASE_HOME): 1 wrong pitch entitles BASE_FIRST, exactly 3 wrong
//     pitches entitles BASE_SECOND (via 1st) or BASE_HOME_SCORED for the last batter (§12), 4+ returns
//     to BASE_FIRST (§39 Tulkinnat);
//   - runners on field (BASE_FIRST..BASE_THIRD): 2+ wrong pitches entitle from+1, or 1 wrong pitch if
//     the ball landed outside the playing area (off_field_pitch).
static FreeWalkEntitlement determine_free_walk_entitlement(
    const MatchSession* match, const HalfInningState* his, const RefereeState* referee, const Scoreboard* scoreboard,
    int balls, bool off_field_pitch
)
{
    FreeWalkEntitlement best = {.runner = -1, .from = BASE_NONE, .to = BASE_NONE};
    BaseID best_start = BASE_NONE;
    const int bat_base = team_player_begin(match->batting_team);

    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        const int pid = bat_base + slot;
        const BattingPresence presence = match->players[pid].batting.presence;
        // §39: a runner who has accepted a walk already stands, legally, on the base it gave him, even
        // while his body is still on the way there; the next walk starts from that base.
        const BaseID base = presence.state == PLAYER_STATE_ADVANCING_FREELY
                                ? referee->batting_players[slot].current_safety_base
                                : presence.base_id;
        if (!base_is_index(base)) continue;
        if (presence.state == PLAYER_STATE_WOUNDED || presence.state == PLAYER_STATE_OUT ||
            presence.state == PLAYER_STATE_SCORED || presence.state == PLAYER_STATE_IDLE) {
            continue;
        }

        const BaseID start_base = referee->batting_players[slot].base_at_pitch_start;
        const int cmp = base_cmp(base, best.from);
        int takes_lead = 0;
        if (cmp > 0) {
            takes_lead = 1;
        } else if (cmp == 0 && best.runner != -1) {
            const int start_cmp = base_cmp(start_base, best_start);
            if (start_cmp > 0) {
                takes_lead = 1;
            } else if (start_cmp == 0 && base == BASE_HOME && presence.state != PLAYER_STATE_AT_BAT &&
                       match->players[best.runner].batting.presence.state == PLAYER_STATE_AT_BAT) {
                takes_lead = 1;
            }
        }

        if (takes_lead) {
            best.runner = pid;
            best.from = base;
            best_start = start_base;
        }
    }

    if (best.runner == -1) return best;

    const int required_balls = (best.from == BASE_HOME || off_field_pitch) ? 1 : 2;
    if (balls < required_balls) {
        return (FreeWalkEntitlement){.runner = -1, .from = BASE_NONE, .to = BASE_NONE};
    }

    if (best.from == BASE_HOME) {
        const TeamInfo* team = &scoreboard->teams[get_batting_team_index(scoreboard)];
        const int next_slot = (his->batter_turn == BATTER_TURN_REGULAR)
                                  ? team->batter_order[(team->batter_order_index + 1) % PLAYERS_IN_TEAM]
                                  : team->batter_order[team->batter_order_index];
        const int is_last = is_current_batter_last_batter(
            his->last_batter.designated_index, his->last_batter.has_batted_again, his->runs_in_inning, next_slot,
            his->jokers_left
        );
        best.to = empty_field_wrong_pitch_target(balls, is_last);
    } else {
        best.to = base_get_next(best.from);
    }
    return best;
}

// §8 (Kotiutuskilpailu) — on exactly 2 wrong pitches, the active 3rd-base runner receives a
// free-walk right. The batter at home is never offered a free walk in the contest, and 3 wrong
// pitches is resolved directly by the referee (2 runs, no offer).
static FreeWalkEntitlement determine_contest_free_walk_entitlement(const MatchSession* match, int balls)
{
    FreeWalkEntitlement none = {.runner = -1, .from = BASE_NONE, .to = BASE_NONE};
    if (contest_wrong_pitch_outcome(balls) != CONTEST_WRONG_PITCH_FREE_WALK) {
        return none;
    }

    const int bat_begin = team_player_begin(match->batting_team);
    const int bat_end = team_player_end(match->batting_team);
    for (int pid = bat_begin; pid < bat_end; pid++) {
        const BattingPresence presence = match->players[pid].batting.presence;
        if (presence.base_id != BASE_THIRD) continue;
        if (presence.state == PLAYER_STATE_WOUNDED || presence.state == PLAYER_STATE_OUT ||
            presence.state == PLAYER_STATE_SCORED || presence.state == PLAYER_STATE_IDLE) {
            continue;
        }
        return (FreeWalkEntitlement){.runner = pid, .from = BASE_THIRD, .to = BASE_HOME_SCORED};
    }
    return none;
}
