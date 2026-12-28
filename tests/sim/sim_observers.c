#include "sim_observers.h"
#include <stdio.h>
#include <stdint.h>
#include "rules_state.h"
#include "game_record.h"
#include "world.h"
#include "ai/ai_memory.h"
#include "actions/batting_system.h"
#include "rules_pure/base_control.h" // BALL_MAX_OFFSET and SWING_POWER_UNITS
#include "actions_pure/swing_geometry.h" // the launch-elevation law the swing observer re-derives
#include "actions_pure/pitching_physics.h" // VERTICAL_ANGLE_LIMIT — where the physics starts missing
#include "rules_pure/player_utils.h" // get_active_batter_index — who is at the plate

#include <stdlib.h>
#include <string.h>
#include <math.h>

int sim_runners_on_base(const SimGame* g)
{
    const MatchSession* m = g->state->match;
    int n = 0;
    const int begin = team_player_begin(m->batting_team);
    const int end = team_player_end(m->batting_team);
    for (int i = begin; i < end; i++) {
        BaseID b = m->players[i].batting.presence.base_id;
        if (b == BASE_FIRST || b == BASE_SECOND || b == BASE_THIRD) n++;
    }
    return n;
}

/* ---- Invariant observer ------------------------------------------------ */

void invariant_observer_init(InvariantObserver* o, long stall_limit)
{
    memset(o, 0, sizeof(*o));
    o->stall_limit = stall_limit;
}

void invariant_observer_hook(const SimGame* g, void* ctx)
{
    InvariantObserver* o = (InvariantObserver*)ctx;
    const GameRulesState* r = g->state->rules;
    const HalfInningState* h = &r->half_inning;
    const Scoreboard* sb = &r->scoreboard;

    int outs = h->outs;
    int balls = h->balls;
    int strikes = h->strikes;
    int runs0 = game_record_current_runs(&r->record, sb, 0);
    int runs1 = game_record_current_runs(&r->record, sb, 1);
    int inning = sb->inning;
    int hasBall = g->state->match->ball.holder;
    int pitch_in_flight = g->state->match->ball.pitch_in_flight;

    // --- Bounds (be conservative: only flag clearly-illegal values) ---
    // The 3-out rule applies to normal/super innings (period < 4); the homerun
    // contest (period >= 4) accumulates outs differently, so only floor it there.
    if (outs < 0 || (sb->period < 4 && outs > 3)) {
        sim_fail((SimGame*)g, "invariant: outs out of range for the current mode");
        return;
    }
    if (strikes < 0 || strikes > 3) {
        sim_fail((SimGame*)g, "invariant: strikes out of [0,3]");
        return;
    }
    if (balls < 0) {
        sim_fail((SimGame*)g, "invariant: balls negative");
        return;
    }
    if (runs0 < 0 || runs1 < 0) {
        sim_fail((SimGame*)g, "invariant: negative run total");
        return;
    }
    if (sb->period < 4 && (h->jokers_left < 0 || h->jokers_left > JOKER_COUNT)) {
        sim_fail((SimGame*)g, "invariant: jokers left out of [0, JOKER_COUNT]");
        return;
    }
    // The contest names its pairs up front, so the pair counter is an index into that list and may
    // reach pair_count (the turn is over) but never pass it. It used to climb into the hundreds while
    // the inning-end handshake ran.
    if (sb->period >= 4 && (r->homerun_contest.pair_index < 0 || r->homerun_contest.pair_index > sb->pair_count)) {
        sim_fail((SimGame*)g, "invariant: homerun pair counter out of [0, pair_count]");
        return;
    }
    if (h->pitch_rights < PITCH_RIGHTS_GRANTED || h->pitch_rights > PITCH_RIGHTS_NEED_RETURN_HOME) {
        sim_fail((SimGame*)g, "invariant: pitch_rights out of enum bounds");
        return;
    }
    if (sb->period >= 4 && h->pitch_rights != PITCH_RIGHTS_GRANTED) {
        sim_fail((SimGame*)g, "invariant: §8 homerun contest must keep pitch_rights GRANTED");
        return;
    }

    // Strict flow precedence (END_INNING > NEXT_PAIR > FOUL): no two reset state machines may be
    // active on the same frame, and a burnt batter must never be seated AT_BAT.
    if (r->referee.foul_state != FOUL_STATE_NONE && r->referee.next_pair_state != HR_PAIR_STATE_NONE) {
        sim_fail((SimGame*)g, "invariant: foul_state and next_pair_state simultaneously active");
        return;
    }
    if (r->referee.foul_state != FOUL_STATE_NONE && r->referee.end_of_inning_state != END_INNING_STATE_NONE) {
        sim_fail((SimGame*)g, "invariant: foul_state and end_of_inning_state simultaneously active");
        return;
    }
    if (r->referee.next_pair_state != HR_PAIR_STATE_NONE && r->referee.end_of_inning_state != END_INNING_STATE_NONE) {
        sim_fail((SimGame*)g, "invariant: next_pair_state and end_of_inning_state simultaneously active");
        return;
    }
    const int bat_base = team_player_begin(g->state->match->batting_team);
    for (int slot = 0; slot < ROSTER_SIZE; slot++) {
        if (g->state->match->players[bat_base + slot].batting.presence.state == PLAYER_STATE_AT_BAT &&
            r->referee.batting_players[slot].status == PLAYER_STATUS_OUT) {
            sim_fail((SimGame*)g, "invariant: player is AT_BAT while referee status is OUT");
            return;
        }
        if (r->referee.batting_players[slot].has_scored &&
            r->referee.batting_players[slot].status == PLAYER_STATUS_OUT) {
            sim_fail((SimGame*)g, "invariant: player has_scored while referee status is OUT");
            return;
        }
    }
    if (!r->referee.wounding_evaluation_active) {
        int safe_holders[BASE_COUNT] = {0};
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            BaseID sb_id = r->referee.batting_players[i].current_safety_base;
            if (sb_id >= BASE_HOME && sb_id < BASE_COUNT) {
                safe_holders[sb_id]++;
                if (safe_holders[sb_id] > 1) {
                    sim_fail((SimGame*)g, "invariant: §20 multiple players hold safety on the same base");
                    return;
                }
            }
        }
    }

    if (!o->initialized) {
        o->initialized = 1;
        o->last_progress_frame = g->frame;
        o->p_outs = outs;
        o->p_balls = balls;
        o->p_strikes = strikes;
        o->p_runs0 = runs0;
        o->p_runs1 = runs1;
        o->p_inning = inning;
        o->p_hasBall = hasBall;
        o->p_pitchInFlight = pitch_in_flight;
        return;
    }

    // Count a pitch on the rising edge into AIRBORNE. (events.pitch_released can't be
    // used here: update_game_frame clears frame events before observers run.)
    if (pitch_in_flight && !o->p_pitchInFlight) {
        o->pitches++;
    }

    // --- Monotonicity (runs/inning never go backwards) ---
    //
    // With ONE carve-out, which is a rule of pesäpallo rather than a concession: the live score is the
    // count for the CURRENT period, and the referee zeroes both teams' counts as it rolls the inning
    // over into a new one (advance_scoreboard_for_inning_end — every reset there sits after the
    // inning++ in the same call, and every one of them zeroes BOTH teams). So a decrease is legal
    // only when it is a decrease to zero, for both teams, on the very frame the inning moved.
    // Anything else — one team's total falling, a fall to a non-zero number, a fall mid-inning — is
    // still the defect this invariant was written to catch.
    //
    // Without the carve-out this fired on any game long enough to reach a period boundary, and
    // reported it as a stall: a slow-defence probe (a fielder walking instead of running) surfaced
    // as "invariant: run total decreased" in four seeds, which reads as a deadlock and is not one.
    int inning_advanced = (inning != o->p_inning);
    if (runs0 < o->p_runs0 || runs1 < o->p_runs1) {
        if (!inning_advanced || runs0 != 0 || runs1 != 0) {
            sim_fail((SimGame*)g, "invariant: run total decreased outside a period rollover");
            return;
        }
    }
    if (inning < o->p_inning) {
        sim_fail((SimGame*)g, "invariant: inning counter decreased");
        return;
    }

    // --- Progress / liveness ---
    int count_changed = (outs != o->p_outs) || (balls != o->p_balls) || (strikes != o->p_strikes) ||
                        (runs0 != o->p_runs0) || (runs1 != o->p_runs1) || (inning != o->p_inning);
    if (count_changed) o->count_changes++;

    int progressed = count_changed || (hasBall != o->p_hasBall) || (pitch_in_flight != o->p_pitchInFlight);
    if (progressed) {
        o->last_progress_frame = g->frame;
    } else if (o->stall_limit > 0 && (g->frame - o->last_progress_frame) > o->stall_limit) {
        sim_fail((SimGame*)g, "invariant: no progress for stall_limit frames (game stuck)");
        return;
    }

    o->p_outs = outs;
    o->p_balls = balls;
    o->p_strikes = strikes;
    o->p_runs0 = runs0;
    o->p_runs1 = runs1;
    o->p_inning = inning;
    o->p_hasBall = hasBall;
    o->p_pitchInFlight = pitch_in_flight;
}

/* ---- Trace observer ---------------------------------------------------- */

void trace_observer_init(TraceObserver* o, FILE* f, long every)
{
    memset(o, 0, sizeof(*o));
    o->f = f;
    o->every = (every > 0) ? every : 1;
}

void trace_observer_hook(const SimGame* g, void* ctx)
{
    TraceObserver* o = (TraceObserver*)ctx;
    if (!o->f) return;

    if (!o->header_written) {
        fprintf(
            o->f, "frame,period,inning,outs,balls,strikes,runs0,runs1,onBase,ballHome,"
                  "pitch_in_flight,catching_action,hasBall,"
                  "waitBatter,waitWalk,stands_ready,swingDecided,pitchAimed,catchingTimer,batterReadyTimer,"
                  "contactFrame,swingPower,swingVert,wrongPitch,batStyle,batOutcome,cycle_open\n"
        );
        o->header_written = 1;
    }

    if (o->every > 1 && (g->frame % o->every) != 0 && !g->state->match->events.pitch_released) {
        return; // sample, but never drop a pitch-release frame
    }

    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;
    const AIControllerState* ai = g->state->ai_controller;
    fprintf(
        o->f, "%ld,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n", g->frame,
        r->scoreboard.period, r->scoreboard.inning, r->half_inning.outs, r->half_inning.balls, r->half_inning.strikes,
        game_record_current_runs(&r->record, &r->scoreboard, 0),
        game_record_current_runs(&r->record, &r->scoreboard, 1), sim_runners_on_base(g),
        ball_is_home(m, g->state->field_positions), m->ball.pitch_in_flight, (int)m->catching_action.kind,
        m->ball.holder, m->offers.batter_seat, m->offers.free_walk, batter_stands_ready(&m->at_bat), ai->swing.decided,
        m->catching_action.as.pitch.aimed, m->catching_action.timer, ai->batter_ready_timer,
        m->at_bat.swing.contact_frame, m->at_bat.swing.power_active, m->at_bat.swing.vertical_active,
        ai->swing.wrong_pitch, ai->swing.style, (int)r->between_pitch.bat_outcome, batting_cycle_is_open(&m->at_bat)
    );
}

/* ---- Checksum observer ------------------------------------------------- */

void checksum_observer_init(ChecksumObserver* o)
{
    o->hash = 1469598103934665603ULL; // FNV-1a 64-bit offset basis
}

static void fold_bytes(unsigned long long* h, const void* p, size_t n)
{
    const unsigned char* b = (const unsigned char*)p;
    unsigned long long x = *h;
    for (size_t i = 0; i < n; i++) {
        x ^= b[i];
        x *= 1099511628211ULL; // FNV-1a 64-bit prime
    }
    *h = x;
}
#define FOLD(h, v) fold_bytes(&(h), &(v), sizeof(v))

static void fold_integer(unsigned long long* h, uint32_t value)
{
    fold_bytes(h, &value, sizeof(value));
}
#define FOLD_INTEGER(h, v) fold_integer(&(h), (v))

void checksum_observer_hook(const SimGame* g, void* ctx)
{
    // Fingerprint *curated game-meaningful state*, not raw MatchSession bytes, so that a struct
    // reshaped without changing what the game does (a field moved, a padding byte) leaves it alone.
    // (It began as a workaround for player name pointers inside the World; there are none now.)
    // Integers occupy four bytes in the fingerprint regardless of their storage type; floats
    // retain their own representation. Turning a flag into a bool is not a change in play.
    ChecksumObserver* o = (ChecksumObserver*)ctx;
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;
    unsigned long long h = o->hash;

    FOLD_INTEGER(h, m->batting_team);
    for (int i = 0; i < TOTAL_PLAYERS; i++) {
        const PlayerInfo* p = &m->players[i];
        FOLD(h, p->body.location.x);
        FOLD(h, p->body.location.y);
        FOLD(h, p->body.location.z);
        FOLD_INTEGER(h, p->batting.presence.base_id);
        FOLD_INTEGER(h, p->batting.presence.state);
        FOLD_INTEGER(h, p->fielding.post);
    }
    FOLD(h, m->ball.location.x);
    FOLD(h, m->ball.location.y);
    FOLD(h, m->ball.location.z);
    FOLD(h, m->ball.velocity.x);
    FOLD(h, m->ball.velocity.y);
    FOLD(h, m->ball.velocity.z);
    FOLD_INTEGER(h, m->ball.moving);
    FOLD_INTEGER(h, m->ball.on_ground);
    FOLD_INTEGER(h, m->ball.holder);
    FOLD_INTEGER(h, m->catching.controlled_fielder);
    // Folded as the code it was folded as when it was an enum whose in-flight value was 2, so that moving
    // it onto the ball and making it a yes/no did not move the recorded baseline.
    const int pitch_code = m->ball.pitch_in_flight ? 2 : 0;
    FOLD_INTEGER(h, pitch_code);
    FOLD_INTEGER(h, m->catching_action.kind);
    // The swing, as declared. This replaces the meter counter that used to be folded here — and the
    // replacement is a large part of why this slice re-baselines the hash deliberately: the fingerprint
    // now tracks the VALUES a producer declared rather than the level a shared meter had reached.
    FOLD_INTEGER(h, m->at_bat.swing.contact_frame);
    FOLD_INTEGER(h, m->at_bat.swing.power_active);
    FOLD(h, m->at_bat.swing.power);
    FOLD_INTEGER(h, m->at_bat.swing.vertical_active);
    FOLD(h, m->at_bat.swing.vertical);

    // The engine's random stream is World state: it determines every future engine draw, so two
    // worlds that agree on everything else but not on this do NOT have the same future. The AI
    // controller's seed is deliberately NOT folded in — it lives outside the World by design.
    FOLD_INTEGER(h, m->rng_seed);

    FOLD_INTEGER(h, r->half_inning.outs);
    FOLD_INTEGER(h, r->half_inning.balls);
    FOLD_INTEGER(h, r->half_inning.strikes);
    FOLD_INTEGER(h, r->scoreboard.inning);
    FOLD_INTEGER(h, r->scoreboard.period);
    FOLD_INTEGER(h, game_record_current_runs(&r->record, &r->scoreboard, 0));
    FOLD_INTEGER(h, game_record_current_runs(&r->record, &r->scoreboard, 1));
    FOLD_INTEGER(h, r->scoreboard.teams[0].batter_order_index);
    FOLD_INTEGER(h, r->scoreboard.teams[1].batter_order_index);

    // §12's own state. The batting order alone does not say when the turn ends: the designation, the
    // joker count and the pronounced verdict each determine a different future, so a checksum that
    // omitted them would call two genuinely different half-innings identical. (The counters this
    // replaced were never folded — the omission is being closed, not inherited.)
    FOLD_INTEGER(h, r->half_inning.jokers_left);
    FOLD_INTEGER(h, r->half_inning.last_batter.designated_index);
    FOLD_INTEGER(h, r->half_inning.last_batter.last_regular_index);
    FOLD_INTEGER(h, r->half_inning.last_batter.has_batted_again);
    FOLD_INTEGER(h, r->half_inning.last_batter.turn_exhausted);
    FOLD_INTEGER(h, r->half_inning.pitch_rights);
    FOLD_INTEGER(h, r->half_inning.batter_turn);

    o->hash = h;
}

/* ---- Box-score observer ------------------------------------------------ */

#define BOX_PLAYER_COUNT TOTAL_PLAYERS

void box_score_observer_init(BoxScoreObserver* o, FILE* log)
{
    memset(o, 0, sizeof(*o));
    o->log = log;
    o->contact_power_min = 9999; // so the first contact sets a real minimum
    o->contact_power_max = -9999;
}

// Play-by-play line, prefixed with where we are in the game. No-op when silent.
static void pbp(const BoxScoreObserver* o, const SimGame* g, const GameRulesState* r, const char* msg)
{
    if (!o->log) return;
    fprintf(
        o->log, "  f%-6ld P%d I%d %d-%d %dout | %s\n", g->frame, r->scoreboard.period, r->scoreboard.inning,
        r->half_inning.balls, r->half_inning.strikes, r->half_inning.outs, msg
    );
}

void box_score_observer_hook(const SimGame* g, void* ctx)
{
    BoxScoreObserver* o = (BoxScoreObserver*)ctx;
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;
    const HalfInningState* h = &r->half_inning;
    const Scoreboard* sb = &r->scoreboard;

    int pitch_in_flight = m->ball.pitch_in_flight;
    int batOutcome = (int)r->between_pitch.bat_outcome;
    int foulState = (int)r->referee.foul_state;
    int woundingEval = r->referee.wounding_evaluation_active;
    const int runs0 = game_record_current_runs(&r->record, sb, 0);
    const int runs1 = game_record_current_runs(&r->record, sb, 1);

    if (!o->initialized) {
        o->initialized = 1;
        o->p_pitchInFlight = pitch_in_flight;
        o->p_batOutcome = batOutcome;
        o->p_foulState = foulState;
        o->p_woundingEval = woundingEval;
        o->p_outs = h->outs;
        o->p_balls = h->balls;
        o->p_strikes = h->strikes;
        o->p_runs0 = runs0;
        o->p_runs1 = runs1;
        o->p_inning = sb->inning;
        o->p_period = sb->period;
        o->p_throwing = (m->catching_action.kind == CATCHING_ACTION_THROWING);
        for (int i = 0; i < BOX_PLAYER_COUNT; i++) {
            o->p_baseId[i] = (int)m->players[i].batting.presence.base_id;
            o->p_state[i] = (int)m->players[i].batting.presence.state;
        }
        for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
            o->p_refStatus[i] = (int)r->referee.batting_players[i].status;
        }
        return;
    }

    // Inning / period rollover — a natural section header for the play-by-play.
    if (sb->inning != o->p_inning || sb->period != o->p_period) {
        char buf[64];
        snprintf(buf, sizeof(buf), "--- half-inning over (now period %d, inning %d) ---", sb->period, sb->inning);
        pbp(o, g, r, buf);
    }

    // Pitch released: rising edge into AIRBORNE (events.pitch_released is already cleared).
    // Also bin realized toss height purely from the physical launch velocity, independent of any
    // controller's internal strategy representation.
    if (pitch_in_flight && !o->p_pitchInFlight) {
        o->pitches++;
        float pitchPower = (m->ball.velocity.y - PITCH_BASE_SPEED) / PITCH_POWER_CONSTANT;
        int hbin = (pitchPower < 0.35f) ? 0 : (pitchPower < 0.65f ? 1 : 2);
        o->pitch_height_bins[hbin]++;
        pbp(o, g, r, "pitch released");
    }

    // Contact / whiff: bat_outcome is sticky per pitch, so count the transition into it.
    if (batOutcome != o->p_batOutcome) {
        if (batOutcome == BAT_OUTCOME_HIT) {
            o->contacts++;
            // Contact only — fair/foul is the referee's later call (a foul shows up as a STRIKE).
            pbp(o, g, r, "contact (bat meets ball)");
            // Actualized power and direction of THIS batted ball (all styles), for AI tuning.
            int power = (int)(m->at_bat.swing.power * SWING_POWER_UNITS + 0.5f);
            o->contact_power_sum += power;
            o->contact_power_n++;
            if (power < o->contact_power_min) o->contact_power_min = power;
            if (power > o->contact_power_max) o->contact_power_max = power;
            // Realized horizontal launch direction of full (non-bunt) swings, read purely from
            // World state (swing power >= SWING_BUNT_MAX_POWER and actual ball velocity) so this
            // observer never depends on any controller's internal strategy representation.
            // atan2(vx, -vz) is the true flight heading (0 = straight to centre) and is constant
            // after launch. dir_bins splits ±(2 * BATTER_ANGLE_LIMIT) into 5 equal buckets (right→left).
            if (m->at_bat.swing.power >= SWING_BUNT_MAX_POWER) {
                const float half_fan = 2.0f * BATTER_ANGLE_LIMIT;
                float heading = atan2f(m->ball.velocity.x, -m->ball.velocity.z);
                int bin = (int)((heading + half_fan) / (2.0f * half_fan) * 5.0f);
                if (bin < 0) bin = 0;
                if (bin > 4) bin = 4;
                o->dir_bins[bin]++;
            }
        } else if (batOutcome == BAT_OUTCOME_MISSED) {
            o->whiffs++;
            pbp(o, g, r, "swing and a miss");
        }
        // The style-1 "meter error" measurement stood here: the gap between the power the AI meant
        // to release at and the level the meter had actually reached when its click got through a
        // lock cycle. It is gone because the gap is: the controller declares a power and the engine
        // uses that number. A band whose value is structurally zero measures nothing, and keeping it
        // would read as coverage.
    }

    // Koppi (fly catch): rising edge into the referee's wounding evaluation period.
    if (woundingEval == 1 && o->p_woundingEval == 0) {
        o->koppi_catches++;
        pbp(o, g, r, "KOPPI (fly ball caught)");
    }

    // Count deltas (only increments are real events; resets to 0 are bookkeeping).
    if (h->strikes > o->p_strikes) {
        o->strikes_called += h->strikes - o->p_strikes;
        pbp(o, g, r, "STRIKE");
    }
    if (h->balls > o->p_balls) {
        o->balls_called += h->balls - o->p_balls;
        pbp(o, g, r, "BALL");
    }
    if (h->outs > o->p_outs) {
        o->outs_made += h->outs - o->p_outs;
        pbp(o, g, r, "OUT");
    }
    if (runs0 > o->p_runs0 || runs1 > o->p_runs1) {
        o->runs_scored += (runs0 - o->p_runs0) + (runs1 - o->p_runs1);
        char buf[64];
        snprintf(buf, sizeof(buf), "RUN scored! (%d–%d)", runs0, runs1);
        pbp(o, g, r, buf);
    }

    // Foul / out of bounds: the referee arms FOUL_STATE_DETECTED when a batted ball lands outside
    // the lines. Counting the rising edge gives the "actualized out of bounds" rate (fouls/contacts).
    if (foulState == FOUL_STATE_DETECTED && o->p_foulState != FOUL_STATE_DETECTED) {
        o->fouls++;
        pbp(o, g, r, "FOUL (out of bounds)");
    }

    // Throw to a base started: a rising edge into CATCHING_ACTION_THROWING, which only
    // begin_throw_windup raises. (A drop counter was tried here and removed — a §30 drop's post-frame
    // state aliases a reset that also clears a fielder's ball; see sim_observers.h.)
    int throwing = (m->catching_action.kind == CATCHING_ACTION_THROWING);
    if (throwing == 1 && o->p_throwing == 0) {
        o->throws++;
        pbp(o, g, r, "throw to a base (windup)");
    }
    o->p_throwing = throwing;

    // Base running. We want to answer: when a runner reaches 3rd, do they try for home, and if
    // so do they score, get thrown out, get wounded — or just strand? A runner heading home keeps
    // base_id==THIRD (the source) until they touch home (BASE_HOME_SCORED), so "running from third"
    // = at base 3 in a RUNNING state.
    for (int i = 0; i < BOX_PLAYER_COUNT; i++) {
        int base = (int)m->players[i].batting.presence.base_id;
        int prev = o->p_baseId[i];
        int state = (int)m->players[i].batting.presence.state;
        int pstate = o->p_state[i];

        if (base != prev) {
            if (prev == BASE_HOME && base == BASE_FIRST) {
                o->reached_base++;
                pbp(o, g, r, "batter reached first");
            } else if (base == BASE_SECOND && prev != BASE_SECOND) {
                o->reached_second++;
                pbp(o, g, r, "runner reached second");
            } else if (base == BASE_THIRD && prev != BASE_THIRD) {
                o->reached_third++;
                pbp(o, g, r, "runner reached third");
            }
        }
        if (state == PLAYER_STATE_SCORED && pstate != PLAYER_STATE_SCORED) {
            // §41 / §26 runs from third land on BASE_HOME_SCORED; §42 run-of-honor overtaking
            // retires the batter off third with current_safety_base == BASE_NONE (run already
            // counted on the scoreboard at 3rd-base arrival — do not double-count as from-third).
            if (player_is_batting(m, i) &&
                r->referee.batting_players[player_slot(i)].current_safety_base == BASE_HOME_SCORED) {
                o->scored_from_third++;
                pbp(o, g, r, "runner came home from third — SCORED");
            } else {
                pbp(o, g, r, "run-of-honor batter retired off third (§42)");
            }
        }
        if ((base == BASE_FIRST || base == BASE_SECOND || base == BASE_THIRD) && base > o->furthest_base) {
            o->furthest_base = base;
        }
        // Broke for home: at 3rd and just entered RUNNING.
        if (base == BASE_THIRD && state == PLAYER_STATE_RUNNING && pstate != PLAYER_STATE_RUNNING) {
            o->ran_from_third++;
            pbp(o, g, r, "runner on third breaks for home");
        }
        // Lost while on/from third (the "thrown out at home" vs "stranded" distinction).
        int onThird = (base == BASE_THIRD || prev == BASE_THIRD);
        if (onThird && state == PLAYER_STATE_OUT && pstate != PLAYER_STATE_OUT) {
            o->out_from_third++;
            pbp(o, g, r, "runner from third is OUT");
        }
        if (onThird && state == PLAYER_STATE_WOUNDED && pstate != PLAYER_STATE_WOUNDED) {
            o->wound_from_third++;
            pbp(o, g, r, "runner from third is WOUNDED");
        }

        o->p_baseId[i] = base;
        o->p_state[i] = state;
    }

    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        int refStatus = (int)r->referee.batting_players[i].status;
        if (refStatus == PLAYER_STATUS_WOUNDED && o->p_refStatus[i] != PLAYER_STATUS_WOUNDED) {
            o->wounds++;
        }
        o->p_refStatus[i] = refStatus;
    }

    o->p_pitchInFlight = pitch_in_flight;
    o->p_batOutcome = batOutcome;
    o->p_foulState = foulState;
    o->p_woundingEval = woundingEval;
    o->p_outs = h->outs;
    o->p_balls = h->balls;
    o->p_strikes = h->strikes;
    o->p_runs0 = runs0;
    o->p_runs1 = runs1;
    o->p_inning = sb->inning;
    o->p_period = sb->period;
}

/* ---- Fielding observer ------------------------------------------------- */

// A chase that has run this long without possession was never going to end in one — a foul that
// nobody picked up, a ball parked out of bounds waiting for the reset. Counting it would drag the
// recovery mean toward the length of the timeout rather than the length of a chase.
#define FIELDING_WINDOW_CAP_FRAMES 3000L

// A per-frame displacement this large is not a step: it is a teleport — a reset placing players at
// their home locations, or a substitution. Folding those into the speed probe would swamp it.
#define FIELDING_MAX_HONEST_STEP 1.155

void fielding_observer_init(FieldingObserver* o)
{
    memset(o, 0, sizeof(*o));
}

void fielding_observer_hook(const SimGame* g, void* ctx)
{
    FieldingObserver* o = (FieldingObserver*)ctx;
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;

    int batOutcome = (int)r->between_pitch.bat_outcome;
    int control = m->catching.controlled_fielder;

    if (!o->initialized) {
        o->initialized = 1;
        o->p_batOutcome = batOutcome;
        o->p_controlled = control;
        if (control != -1) o->p_controlLocation = m->players[control].body.location;
        return;
    }

    // The speed probe. Only frames where the SAME player stayed controlled and was moving count —
    // a control change is a different player's position, not a step this one took.
    if (control != -1 && control == o->p_controlled && m->players[control].motion.moving == 1) {
        float dx = m->players[control].body.location.x - o->p_controlLocation.x;
        float dz = m->players[control].body.location.z - o->p_controlLocation.z;
        double step = sqrt((double)(dx * dx + dz * dz));
        if (step < FIELDING_MAX_HONEST_STEP) {
            o->step_frames++;
            o->step_sum += step;
        }
    }

    // A chase window opens the frame the referee promotes the bat outcome to HIT.
    if (batOutcome == BAT_OUTCOME_HIT && o->p_batOutcome != BAT_OUTCOME_HIT) {
        o->chasing = 1;
        o->chase_start_frame = g->frame;
    }

    if (o->chasing) {
        if (control != -1) {
            float dx = m->players[control].body.location.x - m->catching.ball_target_point.x;
            float dz = m->players[control].body.location.z - m->catching.ball_target_point.z;
            o->chase_samples++;
            o->chase_dist_sum += sqrt((double)(dx * dx + dz * dz));
        }

        long elapsed = g->frame - o->chase_start_frame;
        if (m->ball.holder != -1) {
            o->recoveries++;
            o->recovery_frames_sum += elapsed;
            if (elapsed > o->recovery_frames_max) o->recovery_frames_max = elapsed;
            o->chasing = 0;
        } else if (elapsed > FIELDING_WINDOW_CAP_FRAMES || batOutcome != BAT_OUTCOME_HIT) {
            o->abandoned++;
            o->chasing = 0;
        }
    }

    o->p_batOutcome = batOutcome;
    o->p_controlled = control;
    if (control != -1) o->p_controlLocation = m->players[control].body.location;
}

void batting_selection_observer_init(BattingSelectionObserver* o)
{
    memset(o, 0, sizeof(*o));
    o->p_batter = -1;
    o->p_designated = -1;
}

void batting_selection_observer_hook(const SimGame* g, void* ctx)
{
    BattingSelectionObserver* o = (BattingSelectionObserver*)ctx;
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;

    const int waiting = m->offers.batter_seat;
    const int batter = get_active_batter_index(m);
    const int designated = r->half_inning.last_batter.designated_index;
    const int inning = r->scoreboard.inning;

    if (!o->initialized) {
        o->initialized = 1;
        o->p_waiting = waiting;
        o->p_batter = batter;
        o->p_designated = designated;
        o->p_inning = inning;
        return;
    }

    if (inning != o->p_inning) o->half_innings++;

    // A plate entry is the rising edge of somebody being at the plate. Reading it off the plate
    // rather than off events.batter_entered is deliberate: frame events are cleared before
    // observers run, and the plate is the durable fact the event was about.
    //
    // Only an entry that answered an open prompt is a SEATING. A foul reset puts the previous
    // batter back at the plate with no decision made anywhere, and folding those in would move
    // the selection bands for a reason that has nothing to do with selection — measured at 65 of
    // 337 entries on the code this observer was written against.
    if (batter != -1 && o->p_batter == -1) {
        if (o->p_waiting == 1) {
            long frames = g->frame - o->prompt_frame;
            o->at_bats++;
            if (m->players[batter].batting.joker != JOKER_REGULAR) o->joker_at_bats++;
            o->answer_frames_sum += frames;
            if (frames > o->answer_frames_max) o->answer_frames_max = frames;
        } else {
            o->restorations++;
        }
    }

    // A prompt that closes with nobody at the plate was either overtaken by the half-inning
    // ending — which is ordinary play, the question was still on the table when the third burn
    // landed — or it evaporated mid-play, which is the deadlock family. Only the second is a
    // finding, so they are never added together.
    if (waiting == 0 && o->p_waiting == 1 && batter == -1) {
        if (r->referee.end_of_inning_state != END_INNING_STATE_NONE) {
            o->cancelled++;
        } else {
            o->abandoned++;
        }
    }

    if (waiting == 1 && o->p_waiting == 0) {
        o->prompts++;
        o->prompt_frame = g->frame;
    }

    // §12's opening designation, sampled the frame it is first made.
    if (designated != -1 && o->p_designated == -1) {
        o->designations++;
        const int designated_pid = team_player_id(m->batting_team, designated);
        if (m->players[designated_pid].batting.joker != JOKER_REGULAR) o->joker_designations++;
    }

    o->p_waiting = waiting;
    o->p_batter = batter;
    o->p_designated = designated;
    o->p_inning = inning;
}

/* ---- Swing observer ---------------------------------------------------- */

void swing_observer_init(SwingObserver* o)
{
    memset(o, 0, sizeof(*o));
    o->decided_frame = -1;
    o->lead_frames_min = -1; // "nothing seen yet", distinct from a real margin of zero
}

void swing_observer_hook(const SimGame* g, void* ctx)
{
    SwingObserver* o = (SwingObserver*)ctx;
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;

    const int outcome = (int)r->between_pitch.bat_outcome;
    // "Every value this swing needs is now in" — the last declaration landing. Read off the declared
    // values now, where it used to be read off a phase a producer drove forward; the QUANTITY the
    // band is about, how many frames of margin the producer left, is unchanged by that.
    const int swing_done = (m->at_bat.swing.power_active && m->at_bat.swing.vertical_active);
    const int stands_ready = batter_stands_ready(&m->at_bat);

    if (!o->initialized) {
        o->initialized = 1;
        o->p_batOutcome = outcome;
        o->p_swing_done = swing_done;
        o->p_batterReady = stands_ready;
        o->p_ball_vy = m->ball.velocity.y;
        o->p_ball_x = m->ball.location.x;
        o->p_stopped = m->at_bat.swing_stopped;
        return;
    }

    // A fresh batter clears the decision mark: a margin is only meaningful within one pitch.
    if (stands_ready == 1 && o->p_batterReady == 0) o->decided_frame = -1;

    if (swing_done && !o->p_swing_done) o->decided_frame = g->frame;

    // The outcome edge is the contact frame. Read the ball from LAST frame: by the time observers
    // run, a contact has already replaced the velocity with the batted one.
    if (outcome != o->p_batOutcome && o->p_batOutcome == (int)BAT_OUTCOME_NONE) {
        const int off_plate = (o->p_ball_x >= BALL_MAX_OFFSET || o->p_ball_x <= -BALL_MAX_OFFSET);
        o->swings++;

        if (o->decided_frame >= 0) {
            long lead = g->frame - o->decided_frame;
            o->lead_frames_sum += lead;
            o->lead_frames_n++;
            if (o->lead_frames_min < 0 || lead < o->lead_frames_min) o->lead_frames_min = lead;
        }

        if (outcome == (int)BAT_OUTCOME_MISSED) {
            // The two causes are asked in the engine's own order: the plate check gates the
            // elevation check, so a ball out of reach is never also blamed on timing.
            if (off_plate) {
                o->miss_offplate++;
            } else {
                o->miss_elevation++;
            }
        }
        if (!off_plate) {
            // The elevation the swing actually produced, re-derived through the production law from
            // the values the engine used. Zero is dead centre.
            float v =
                swing_vertical_angle(m->at_bat.swing.vertical_active ? m->at_bat.swing.vertical : 0.0f, o->p_ball_vy);
            float av = v < 0.0f ? -v : v;
            o->elev_abs_sum += av;
            o->elev_n++;
            if (av > VERTICAL_ANGLE_LIMIT / 2.0f) o->near_misses++;
        }
    }

    // A declined swing: the engine stopped the batting before contact and no outcome was ever
    // promoted. Counted on swing_stopped's own rising edge — the first version read the batter
    // going un-ready instead, which reads ZERO, because stands_ready drops when the swing STARTS
    // and not when it ends. An instrument's first reading is worth distrusting as much as a test's
    // first pass.
    const int stopped = m->at_bat.swing_stopped;
    if (stopped == 1 && o->p_stopped == 0) o->passes++;
    o->p_stopped = stopped;

    o->p_batOutcome = outcome;
    o->p_swing_done = swing_done;
    o->p_batterReady = stands_ready;
    o->p_ball_vy = m->ball.velocity.y;
    o->p_ball_x = m->ball.location.x;
}
