/*
    balance.c — headless AI-vs-AI balance report tool.

    Plays seeded whole matches through the real game pipeline (sim_harness.h) and prints
    aggregate scoring, base-running, batting, and fielding rates beside real Superpesis
    reference figures. Supports global or single-side rating overrides and saves
    machine-readable TSV reports for side-by-side comparison via tools/balance/compare.py.

    Changes nothing in the game; compiled by `make check` so it stays in sync with the engine.
*/

#include "ai/ai_memory.h"
#include "parallel.h"
#include "sim_harness.h"
#include "sim_observers.h"
#include "fielding.h"
#include "fixtures.h"
#include "game_record.h"
#include "player_motion.h"
#include "rules_pure/base_control.h"
#include "rules_pure/base_logic.h"
#include "rules_pure/player_utils.h"
#include "season.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BALANCE_FRAME_BUDGET 2000000L
#define BALANCE_MAX_STEPS 24
#define BALANCE_STALL_LIMIT 20000L
#define TICKS_PER_SECOND 50.0

typedef struct {
    int matches;
    int workers;
    unsigned int seed;
    int team0; // -1 = rotate across all 12 clubs
    int team1;
    int innings_per_period;
    int speed[2]; // 0 = club roster default, 1..5 = override all players on side
    int power[2];
    int skip_walks; // 1 = skip dead-ball walk-out on period start for faster sweeps
    int regulation_only; // 1 = stop after regulation periods 0 and 1 (no super inning / contest)
    int contest_matches; // >0 = also run N standalone 5-pair home-run contests for kotiuttaminen rate
    int has_level;
    AILevel level;
    const char* out_path;
    const char* play_log_path;
} BalanceConfig;

typedef struct {
    int active;
    int match_id;
    int period;
    int inning;
    int outs_start;
    int runs_start;
    int wounds_start;
    int runners_mask;
    float hit_speed_mps;
    float hit_heading_deg;
    float hit_loft_deg;
    int bounce_recorded;
    float bounce_x;
    float bounce_z;
    int best_post;
    float best_meet_s;
    float margin_2nd_s;
    int throw_target;
    float throw_peak_m;
    int koppi;
    int laiton;
} PlayLogEntry;

/* Per-match extra observer for metrics BoxScoreObserver/FieldingObserver do not yet count:
 *   - breakthroughs: fair batted balls (bounced fair, no catch, not foul) that cross the field
 *     boundary while still loose (läpilyönti).
 *   - free_walk_offers / accepted: wrong-pitch walk offers raised.
 *   - throw heights & running orientation-vs-velocity slide telemetry.
 *   - optional per-hit play log (one row per batted ball).
 */
typedef struct {
    int initialized;
    int p_bat_outcome;
    int hit_broke_through;
    int p_walk_offer;
    int in_throw;
    float cur_throw_peak;

    long fair_hits; // contacts that bounced fair without foul or fly catch
    int hit_bounced_fair;
    long breakthroughs;
    long walk_offers;

    long throws_tracked;
    long throws_over_6m;
    double throw_peak_sum;
    float throw_peak_max;

    long run_ticks;
    long run_backwards_ticks; // facing > 90 deg from velocity
    long run_sideways_ticks; // facing 30..90 deg from velocity

    FILE* play_log;
    int match_id;
    PlayLogEntry play;
} ExtraObserver;

static void extra_observer_init(ExtraObserver* o, FILE* play_log, int match_id)
{
    memset(o, 0, sizeof(*o));
    o->play_log = play_log;
    o->match_id = match_id;
}

static int count_wounded_on_batting_side(const GameRulesState* r)
{
    int count = 0;
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (r->referee.batting_players[s].status == PLAYER_STATUS_WOUNDED) count++;
    }
    return count;
}

static void flush_play_log_entry(ExtraObserver* o, const GameRulesState* r)
{
    if (!o->play.active || o->play_log == NULL) {
        o->play.active = 0;
        return;
    }
    const PlayLogEntry* p = &o->play;
    int outs_gained = r->half_inning.outs - p->outs_start;
    if (outs_gained < 0) outs_gained = 0;
    int runs_gained = r->half_inning.runs_in_inning - p->runs_start;
    if (runs_gained < 0) runs_gained = 0;
    int wounds_gained = count_wounded_on_batting_side(r) - p->wounds_start;
    if (wounds_gained < 0) wounds_gained = 0;

    fprintf(
        o->play_log, "%d\t%d\t%d\t%d\t%d\t%.2f\t%.1f\t%.1f\t%.2f\t%.2f\t%d\t%.2f\t%.2f\t%d\t%.2f\t%d\t%d\t%d\t%d\t%d\n",
        p->match_id, p->period, p->inning, p->outs_start, p->runners_mask, p->hit_speed_mps, p->hit_heading_deg,
        p->hit_loft_deg, p->bounce_x, p->bounce_z, p->best_post, p->best_meet_s, p->margin_2nd_s, p->throw_target,
        p->throw_peak_m, p->koppi, p->laiton, outs_gained, wounds_gained, runs_gained
    );
    o->play.active = 0;
}

static void begin_play_log_entry(ExtraObserver* o, const SimGame* g)
{
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;
    PlayLogEntry* p = &o->play;
    memset(p, 0, sizeof(*p));
    p->active = 1;
    p->match_id = o->match_id;
    p->period = r->scoreboard.period;
    p->inning = r->scoreboard.inning;
    p->outs_start = r->half_inning.outs;
    p->runs_start = r->half_inning.runs_in_inning;
    p->wounds_start = count_wounded_on_batting_side(r);
    p->throw_target = -1;
    p->best_post = -1;

    for (int b = BASE_FIRST; b < BASE_COUNT; b++) {
        if (get_base_controller(m, &r->referee, (BaseID)b) != -1) {
            p->runners_mask |= (1 << (b - 1));
        }
    }

    const Vector3D v = m->ball.velocity;
    const float horiz = sqrtf(v.x * v.x + v.z * v.z);
    const float spd = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    p->hit_speed_mps = spd * (float)TICKS_PER_SECOND;
    p->hit_heading_deg = atan2f(v.x, -v.z) * 180.0f / (float)PI;
    p->hit_loft_deg = atan2f(v.y, horiz) * 180.0f / (float)PI;

    // When the best and the second-best placed fielder can catch it.
    const int catch_begin = team_player_begin((m->batting_team + 1) % 2);
    BallMeeting meetings[ROSTER_SIZE];
    fielding_meetings(m, &g->state->field_positions->arena, meetings);
    float best_t = 1e9f, second_t = 1e9f;
    for (int s = 0; s < ROSTER_SIZE; s++) {
        if (!player_is_fielding(m, catch_begin + s)) continue;
        const float t = meetings[s].ticks;
        if (t < best_t) {
            second_t = best_t;
            best_t = t;
            p->best_post = m->players[catch_begin + s].fielding.post;
        } else if (t < second_t) {
            second_t = t;
        }
    }
    p->best_meet_s = (best_t < 1e8f) ? (best_t / (float)TICKS_PER_SECOND) : 0.0f;
    p->margin_2nd_s = (second_t < 1e8f && best_t < 1e8f) ? ((second_t - best_t) / (float)TICKS_PER_SECOND) : 0.0f;
}

static void extra_observer_hook(const SimGame* g, void* ctx)
{
    ExtraObserver* o = (ExtraObserver*)ctx;
    const MatchSession* m = g->state->match;
    const GameRulesState* r = g->state->rules;
    const BetweenPitchState* bps = &r->between_pitch;
    const int outcome = (int)bps->bat_outcome;
    const int walk_offer = m->offers.free_walk;

    if (!o->initialized) {
        o->initialized = 1;
        o->p_bat_outcome = outcome;
        o->p_walk_offer = walk_offer;
        return;
    }

    if (outcome != o->p_bat_outcome) {
        if (o->play.active) flush_play_log_entry(o, r);
        o->hit_broke_through = 0;
        o->hit_bounced_fair = 0;
        if (outcome == (int)BAT_OUTCOME_HIT && o->play_log != NULL) {
            begin_play_log_entry(o, g);
        }
    }

    if (o->play.active) {
        if (r->referee.foul_state != FOUL_STATE_NONE) o->play.laiton = 1;
        if (bps->catch_has_been_made && !bps->has_ball_hit_ground) o->play.koppi = 1;
        if (!o->play.bounce_recorded && bps->has_ball_hit_ground == 1) {
            o->play.bounce_recorded = 1;
            o->play.bounce_x = m->ball.location.x;
            o->play.bounce_z = m->ball.location.z;
        }
        if (m->ball.thrown_to != BASE_NONE && m->ball.holder == -1) {
            if (o->play.throw_target == -1) o->play.throw_target = (int)m->ball.thrown_to;
            if (m->ball.location.y > o->play.throw_peak_m) o->play.throw_peak_m = m->ball.location.y;
        }
        if (r->scoreboard.inning != o->play.inning || r->scoreboard.period != o->play.period) {
            flush_play_log_entry(o, r);
        }
    }

    if (outcome == (int)BAT_OUTCOME_HIT && bps->has_ball_hit_ground == 1 && bps->catch_has_been_made == 0 &&
        r->referee.foul_state == FOUL_STATE_NONE) {
        if (!o->hit_bounced_fair) {
            o->hit_bounced_fair = 1;
            o->fair_hits++;
        }
        if (!o->hit_broke_through && m->ball.holder == -1 &&
            is_ball_out_of_bounds(&m->ball, g->state->field_positions)) {
            o->hit_broke_through = 1;
            o->breakthroughs++;
        }
    }

    if (walk_offer == 1 && o->p_walk_offer == 0) {
        o->walk_offers++;
    }

    // Track defensive throw peak heights and running orientation-vs-velocity slide during live play.
    if (m->return_play.kind == RETURN_NONE) {
        if (m->ball.thrown_to != BASE_NONE && m->ball.holder == -1) {
            if (!o->in_throw) {
                o->in_throw = 1;
                o->cur_throw_peak = m->ball.location.y;
            } else if (m->ball.location.y > o->cur_throw_peak) {
                o->cur_throw_peak = m->ball.location.y;
            }
        } else if (o->in_throw) {
            o->in_throw = 0;
            o->throws_tracked++;
            o->throw_peak_sum += (double)o->cur_throw_peak;
            if (o->cur_throw_peak > o->throw_peak_max) o->throw_peak_max = o->cur_throw_peak;
            if (o->cur_throw_peak > 6.0f) o->throws_over_6m++;
        }

        for (int i = 0; i < TOTAL_PLAYERS; i++) {
            const PlayerInfo* pl = &m->players[i];
            if (!pl->motion.moving || !pl->motion.running) continue;
            o->run_ticks++;
            const float vlen =
                sqrtf(pl->body.velocity.x * pl->body.velocity.x + pl->body.velocity.z * pl->body.velocity.z);
            const float olen = sqrtf(
                pl->body.orientation.x * pl->body.orientation.x + pl->body.orientation.z * pl->body.orientation.z
            );
            if (vlen > 0.02f && olen > 0.01f) {
                const float cos_a =
                    (pl->body.velocity.x * pl->body.orientation.x + pl->body.velocity.z * pl->body.orientation.z) /
                    (vlen * olen);
                if (cos_a < 0.0f) {
                    o->run_backwards_ticks++;
                } else if (cos_a < 0.866f) {
                    o->run_sideways_ticks++;
                }
            }
        }
    }

    o->p_bat_outcome = outcome;
    o->p_walk_offer = walk_offer;
}

/* Runs the statistical observers only during regulation play (periods 0 and 1), so
 * home-run contest pairs (which spawn directly on 3rd base) never skew base-reaching
 * or contact rates. InvariantObserver still runs across every period including tiebreaks. */
typedef struct {
    BoxScoreObserver box;
    FieldingObserver fld;
    BattingSelectionObserver sel;
    ExtraObserver extra;
} RegulationObservers;

static void regulation_observers_init(RegulationObservers* ro, FILE* play_log, int match_id)
{
    box_score_observer_init(&ro->box, NULL);
    fielding_observer_init(&ro->fld);
    batting_selection_observer_init(&ro->sel);
    extra_observer_init(&ro->extra, play_log, match_id);
}

static void regulation_observers_hook(const SimGame* g, void* ctx)
{
    if (g->state->rules->scoreboard.period >= 2) return;
    RegulationObservers* ro = (RegulationObservers*)ctx;
    box_score_observer_hook(g, &ro->box);
    fielding_observer_hook(g, &ro->fld);
    batting_selection_observer_hook(g, &ro->sel);
    extra_observer_hook(g, &ro->extra);
}

typedef struct {
    long matches;
    long reg_team_innings;
    long total_team_innings;

    // Regulation runs per match (both teams, periods 0 + 1) — Welford online mean & variance
    double reg_runs_mean;
    double reg_runs_m2;
    long reg_runs_sum;
    long reg_runs_min;
    long reg_runs_max;

    // Total runs including super inning and home-run contest
    long total_runs_sum;
    long reg_team0_runs;
    long reg_team1_runs;
    long kunnarit_sum;

    // Period & match outcomes
    long reg_periods_total;
    long reg_periods_scoreless;
    long team0_periods_won;
    long team1_periods_won;
    long periods_tied;
    long team0_matches_won;
    long matches_decided;
    long super_innings_reached;
    long contests_reached;
    long contests_capped;

    // Box score totals across all matches
    long pitches;
    long pitch_height_bins[3];
    long balls_called;
    long strikes_called;
    long contacts;
    long whiffs;
    long koppi_catches;
    long fouls;
    long wounds;
    long outs;
    long throws;
    long reached_1st;
    long reached_2nd;
    long reached_3rd;
    long ran_from_3rd;
    long scored_from_3rd;
    long out_from_3rd;
    long wound_from_3rd;
    long at_bats;
    long fair_hits;
    long breakthroughs;
    long walk_offers;

    // Fielding totals
    long recoveries;
    long recovery_frames_sum;
    long recovery_frames_max;
    long chase_samples;
    double chase_dist_sum;
    long step_frames;
    double step_sum;

    // Throw height & running-slide feel metrics
    long throws_tracked;
    long throws_over_6m;
    double throw_peak_sum;
    float throw_peak_max;
    long run_ticks;
    long run_backwards_ticks;
    long run_sideways_ticks;

    // Standalone home-run contest kotiuttaminen metrics (when --contest N is set)
    long contest_pairs;
    long contest_runs;

    long total_frames;
} BalanceStats;

static void stats_init(BalanceStats* s)
{
    memset(s, 0, sizeof(*s));
    s->reg_runs_min = 999999;
    s->reg_runs_max = -1;
}

static void stats_record_reg_runs(BalanceStats* s, long reg_runs)
{
    s->matches++;
    s->reg_runs_sum += reg_runs;
    if (reg_runs < s->reg_runs_min) s->reg_runs_min = reg_runs;
    if (reg_runs > s->reg_runs_max) s->reg_runs_max = reg_runs;

    const double x = (double)reg_runs;
    const double delta = x - s->reg_runs_mean;
    s->reg_runs_mean += delta / (double)s->matches;
    const double delta2 = x - s->reg_runs_mean;
    s->reg_runs_m2 += delta * delta2;
}

static void apply_rating_overrides(
    SimGame* g, const BalanceConfig* cfg, int club0, int club1, TeamData override_rosters[2],
    PlayerData override_players[2][ROSTER_SIZE]
)
{
    const int clubs[2] = {club0, club1};
    for (int t = 0; t < 2; t++) {
        override_rosters[t] = g->state->catalog.teams[clubs[t]];
        override_rosters[t].players = override_players[t];
        for (int p = 0; p < ROSTER_SIZE; p++) {
            override_players[t][p] = g->state->catalog.teams[clubs[t]].players[p];
            if (cfg->speed[t] > 0) override_players[t][p].speed = cfg->speed[t];
            if (cfg->power[t] > 0) override_players[t][p].power = cfg->power[t];
        }
    }

    g->state->match_rosters = override_rosters;
    g->state->match_roster_count = 2;
    g->state->rules->scoreboard.teams[0].value = 1;
    g->state->rules->scoreboard.teams[1].value = 2;

    for (int t = 0; t < 2; t++) {
        const int begin = team_player_begin(t);
        for (int slot = 0; slot < ROSTER_SIZE; slot++) {
            if (cfg->speed[t] > 0) g->state->match->players[begin + slot].attributes.speed = cfg->speed[t];
            if (cfg->power[t] > 0) g->state->match->players[begin + slot].attributes.power = cfg->power[t];
        }
    }
}

typedef enum {
    MATCH_PLAY_FAILED = 0,
    MATCH_PLAY_FINISHED = 1,
    MATCH_PLAY_REGULATION_DONE = 2,
    MATCH_PLAY_CONTEST_CAPPED = 3,
} MatchPlayResult;

static MatchPlayResult play_match_to_end(SimGame* g, int skip_walks, int regulation_only)
{
    for (int step = 0; step < BALANCE_MAX_STEPS; step++) {
        if (skip_walks && g->state->match->return_play.kind == RETURN_ENTRANCE) {
            if (!sim_skip_walk_out(g)) return MATCH_PLAY_FAILED;
        }
        if (sim_run_until(g, sim_pred_left_game_screen, BALANCE_FRAME_BUDGET) < 0) return MATCH_PLAY_FAILED;
        if (g->menu.mode == MENU_ENTRY_GAME_OVER) return MATCH_PLAY_FINISHED;
        if (regulation_only && g->menu.mode != MENU_ENTRY_INTER_PERIOD) return MATCH_PLAY_REGULATION_DONE;
        if (!sim_advance_period(g)) return MATCH_PLAY_FAILED;
    }
    return MATCH_PLAY_CONTEST_CAPPED;
}

static double safe_pct(double num, double den)
{
    return (den > 0.0) ? (100.0 * num / den) : 0.0;
}

static double safe_div(double num, double den)
{
    return (den > 0.0) ? (num / den) : 0.0;
}

static void print_usage(const char* prog)
{
    fprintf(
        stderr,
        "Usage: %s [options]\n"
        "  --matches N         Number of full matches to simulate (default: 160)\n"
        "  --workers N         Parallel worker processes (default: CPU cores)\n"
        "  --seed S            First RNG seed (default: 1)\n"
        "  --teams A,B         Fixed club indices 0..11 (default: rotate all 12 clubs)\n"
        "  --innings N         Innings per period (default: 4)\n"
        "  --speed V           Override speed (1..5) for every player on both teams\n"
        "  --power V           Override power (1..5) for every player on both teams\n"
        "  --team0-speed V     Override speed (1..5) for team 0 only\n"
        "  --team0-power V     Override power (1..5) for team 0 only\n"
        "  --team1-speed V     Override speed (1..5) for team 1 only\n"
        "  --team1-power V     Override power (1..5) for team 1 only\n"
        "  --skip-walks        Skip opening walk-outs for faster sweeps\n"
        "  --regulation-only   Stop after regulation periods 0 and 1 (skip tiebreaks)\n"
        "  --contest N         Also run N standalone 5-pair home-run contests (kotiuttaminen rate)\n"
        "  --level LVL         AI level for both sides: easy, hard, master (default: build default)\n"
        "  --out FILE          Write machine-readable TSV report for tools/balance/compare.py\n"
        "  --play-log FILE     Write one TSV row per batted ball for tools/balance/play_summary.py\n",
        prog
    );
}

static int parse_rating(const char* val, int* out)
{
    char* end = NULL;
    long v = strtol(val, &end, 10);
    if (!end || *end != '\0' || v < 1 || v > 5) return 0;
    *out = (int)v;
    return 1;
}

static int parse_args(int argc, char** argv, BalanceConfig* cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->matches = 160;
    cfg->workers = balance_default_workers();
    cfg->seed = 1u;
    cfg->team0 = -1;
    cfg->team1 = -1;
    cfg->innings_per_period = 4;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 2;
        } else if (strcmp(argv[i], "--matches") == 0 && i + 1 < argc) {
            cfg->matches = atoi(argv[++i]);
            if (cfg->matches < 1) {
                fprintf(stderr, "error: --matches must be >= 1\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--workers") == 0 && i + 1 < argc) {
            cfg->workers = atoi(argv[++i]);
            if (cfg->workers < 1 || cfg->workers > BALANCE_MAX_WORKERS) {
                fprintf(stderr, "error: --workers must be 1..%d\n", BALANCE_MAX_WORKERS);
                return 0;
            }
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            cfg->seed = (unsigned int)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--teams") == 0 && i + 1 < argc) {
            int a = -1, b = -1;
            if (sscanf(argv[++i], "%d,%d", &a, &b) != 2 || a < 0 || a >= 12 || b < 0 || b >= 12) {
                fprintf(stderr, "error: --teams expects A,B with indices in 0..11\n");
                return 0;
            }
            cfg->team0 = a;
            cfg->team1 = b;
        } else if (strcmp(argv[i], "--innings") == 0 && i + 1 < argc) {
            cfg->innings_per_period = atoi(argv[++i]);
            if (cfg->innings_per_period < 1 || cfg->innings_per_period > 4) {
                fprintf(stderr, "error: --innings must be 1..4\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--speed") == 0 && i + 1 < argc) {
            int v;
            if (!parse_rating(argv[++i], &v)) {
                fprintf(stderr, "error: --speed must be 1..5\n");
                return 0;
            }
            cfg->speed[0] = cfg->speed[1] = v;
        } else if (strcmp(argv[i], "--power") == 0 && i + 1 < argc) {
            int v;
            if (!parse_rating(argv[++i], &v)) {
                fprintf(stderr, "error: --power must be 1..5\n");
                return 0;
            }
            cfg->power[0] = cfg->power[1] = v;
        } else if (strcmp(argv[i], "--team0-speed") == 0 && i + 1 < argc) {
            if (!parse_rating(argv[++i], &cfg->speed[0])) {
                fprintf(stderr, "error: --team0-speed must be 1..5\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--team0-power") == 0 && i + 1 < argc) {
            if (!parse_rating(argv[++i], &cfg->power[0])) {
                fprintf(stderr, "error: --team0-power must be 1..5\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--team1-speed") == 0 && i + 1 < argc) {
            if (!parse_rating(argv[++i], &cfg->speed[1])) {
                fprintf(stderr, "error: --team1-speed must be 1..5\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--team1-power") == 0 && i + 1 < argc) {
            if (!parse_rating(argv[++i], &cfg->power[1])) {
                fprintf(stderr, "error: --team1-power must be 1..5\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--skip-walks") == 0) {
            cfg->skip_walks = 1;
        } else if (strcmp(argv[i], "--regulation-only") == 0) {
            cfg->regulation_only = 1;
        } else if (strcmp(argv[i], "--contest") == 0 && i + 1 < argc) {
            cfg->contest_matches = atoi(argv[++i]);
            if (cfg->contest_matches < 0) {
                fprintf(stderr, "error: --contest must be >= 0\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--level") == 0 && i + 1 < argc) {
            const char* lv = argv[++i];
            if (strcmp(lv, "easy") == 0) {
                cfg->level = AI_LEVEL_EASY;
            } else if (strcmp(lv, "hard") == 0) {
                cfg->level = AI_LEVEL_HARD;
            } else if (strcmp(lv, "master") == 0) {
                cfg->level = AI_LEVEL_MASTER;
            } else {
                fprintf(stderr, "error: --level expects easy, hard, or master\n");
                return 0;
            }
            cfg->has_level = 1;
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            cfg->out_path = argv[++i];
        } else if (strcmp(argv[i], "--play-log") == 0 && i + 1 < argc) {
            cfg->play_log_path = argv[++i];
        } else {
            fprintf(stderr, "error: unknown or incomplete option '%s'\n", argv[i]);
            print_usage(argv[0]);
            return 0;
        }
    }
    return 1;
}

static void write_tsv_report(const char* path, const BalanceConfig* cfg, const BalanceStats* s, double elapsed_s)
{
    FILE* f = fopen(path, "w");
    if (!f) {
        fprintf(stderr, "error: could not open '%s' for writing\n", path);
        return;
    }

    const double m = (double)s->matches;
    const double reg_sd = (s->matches > 1) ? sqrt(s->reg_runs_m2 / (double)(s->matches - 1)) : 0.0;
    const double reg_sem = (s->matches > 0) ? reg_sd / sqrt(m) : 0.0;
    const double swings = (double)(s->contacts + s->whiffs);
    const double third_resolved = (double)(s->scored_from_3rd + s->out_from_3rd + s->wound_from_3rd);
    const double third_stranded = (double)s->reached_3rd - third_resolved;

    fprintf(f, "# PNB balance report\n");
    fprintf(f, "meta\tmatches\t%ld\n", s->matches);
    fprintf(f, "meta\tseed\t%u\n", cfg->seed);
    fprintf(f, "meta\tinnings\t%d\n", cfg->innings_per_period);
    fprintf(f, "meta\tteams\t%d,%d\n", cfg->team0, cfg->team1);
    fprintf(f, "meta\tspeed\t%d,%d\n", cfg->speed[0], cfg->speed[1]);
    fprintf(f, "meta\tpower\t%d,%d\n", cfg->power[0], cfg->power[1]);
    fprintf(f, "meta\telapsed_s\t%.3f\n", elapsed_s);

    fprintf(f, "metric\truns_reg_per_match\t%.4f\t%.4f\t~11.0 (Superpesis)\n", s->reg_runs_mean, reg_sem);
    fprintf(f, "metric\truns_reg_sd\t%.4f\t0\t\n", reg_sd);
    fprintf(f, "metric\truns_total_per_match\t%.4f\t0\t\n", safe_div((double)s->total_runs_sum, m));
    fprintf(
        f, "metric\truns_per_team_inning\t%.4f\t0\t%.2f (Season model)\n",
        safe_div((double)s->reg_runs_sum, (double)s->reg_team_innings), (double)SEASON_RUNS_PER_TEAM_INNING
    );
    fprintf(f, "metric\tkunnarit_per_match\t%.4f\t0\t\n", safe_div((double)s->kunnarit_sum, m));
    fprintf(f, "metric\tteam0_reg_runs\t%.4f\t0\t\n", safe_div((double)s->reg_team0_runs, m));
    fprintf(f, "metric\tteam1_reg_runs\t%.4f\t0\t\n", safe_div((double)s->reg_team1_runs, m));
    fprintf(
        f, "metric\tteam0_period_win_pct\t%.2f\t0\t\n",
        safe_pct((double)s->team0_periods_won, (double)s->reg_periods_total)
    );
    fprintf(
        f, "metric\tteam1_period_win_pct\t%.2f\t0\t\n",
        safe_pct((double)s->team1_periods_won, (double)s->reg_periods_total)
    );
    fprintf(f, "metric\tperiod_tie_pct\t%.2f\t0\t\n", safe_pct((double)s->periods_tied, (double)s->reg_periods_total));
    fprintf(
        f, "metric\tteam0_match_win_pct\t%.2f\t0\t\n",
        safe_pct((double)s->team0_matches_won, (double)s->matches_decided)
    );
    fprintf(
        f, "metric\tscoreless_period_pct\t%.2f\t0\t\n",
        safe_pct((double)s->reg_periods_scoreless, (double)s->reg_periods_total)
    );
    fprintf(f, "metric\tsuper_inning_pct\t%.2f\t0\t\n", safe_pct((double)s->super_innings_reached, m));
    fprintf(f, "metric\tcontest_pct\t%.2f\t0\t\n", safe_pct((double)s->contests_reached, m));

    fprintf(f, "metric\tat_bats_per_match\t%.2f\t0\t\n", safe_div((double)s->at_bats, m));
    fprintf(f, "metric\treached_1st_per_match\t%.2f\t0\t\n", safe_div((double)s->reached_1st, m));
    fprintf(f, "metric\treached_1st_per_ab_pct\t%.2f\t0\t\n", safe_pct((double)s->reached_1st, (double)s->at_bats));
    fprintf(f, "metric\treached_2nd_per_match\t%.2f\t0\t\n", safe_div((double)s->reached_2nd, m));
    fprintf(
        f, "metric\treached_2nd_per_1st_pct\t%.2f\t0\t\n", safe_pct((double)s->reached_2nd, (double)s->reached_1st)
    );
    fprintf(f, "metric\treached_3rd_per_match\t%.2f\t0\t\n", safe_div((double)s->reached_3rd, m));
    fprintf(
        f, "metric\treached_3rd_per_2nd_pct\t%.2f\t0\t\n", safe_pct((double)s->reached_3rd, (double)s->reached_2nd)
    );
    fprintf(
        f, "metric\tscored_from_3rd_pct\t%.2f\t0\t\n", safe_pct((double)s->scored_from_3rd, (double)s->reached_3rd)
    );
    fprintf(f, "metric\tout_from_3rd_pct\t%.2f\t0\t\n", safe_pct((double)s->out_from_3rd, (double)s->reached_3rd));
    fprintf(f, "metric\twound_from_3rd_pct\t%.2f\t0\t\n", safe_pct((double)s->wound_from_3rd, (double)s->reached_3rd));
    fprintf(
        f, "metric\tstranded_3rd_pct\t%.2f\t0\t\n",
        safe_pct(third_stranded > 0.0 ? third_stranded : 0.0, (double)s->reached_3rd)
    );

    fprintf(f, "metric\tpitches_per_match\t%.2f\t0\t\n", safe_div((double)s->pitches, m));
    fprintf(f, "metric\tballs_per_match\t%.2f\t0\t\n", safe_div((double)s->balls_called, m));
    fprintf(f, "metric\twalk_offers_per_match\t%.2f\t0\t\n", safe_div((double)s->walk_offers, m));
    fprintf(f, "metric\tcontacts_per_match\t%.2f\t0\t\n", safe_div((double)s->contacts, m));
    fprintf(f, "metric\tcontact_pct\t%.2f\t0\t\n", safe_pct((double)s->contacts, swings));
    fprintf(f, "metric\tlaiton_per_contact_pct\t%.2f\t0\t\n", safe_pct((double)s->fouls, (double)s->contacts));
    fprintf(f, "metric\tkoppi_per_contact_pct\t%.2f\t0\t\n", safe_pct((double)s->koppi_catches, (double)s->contacts));
    fprintf(f, "metric\twounds_per_match\t%.2f\t0\t\n", safe_div((double)s->wounds, m));
    fprintf(f, "metric\tbreakthroughs_per_match\t%.2f\t0\t\n", safe_div((double)s->breakthroughs, m));
    fprintf(
        f, "metric\tbreakthrough_per_fair_pct\t%.2f\t0\t\n", safe_pct((double)s->breakthroughs, (double)s->fair_hits)
    );

    fprintf(f, "metric\touts_per_match\t%.2f\t0\t\n", safe_div((double)s->outs, m));
    fprintf(f, "metric\tthrows_per_match\t%.2f\t0\t\n", safe_div((double)s->throws, m));
    fprintf(
        f, "metric\trecovery_mean_s\t%.3f\t0\t\n",
        safe_div((double)s->recovery_frames_sum, (double)s->recoveries) / TICKS_PER_SECOND
    );
    fprintf(f, "metric\trecovery_max_s\t%.3f\t0\t\n", (double)s->recovery_frames_max / TICKS_PER_SECOND);
    fprintf(f, "metric\tchase_dist_mean\t%.3f\t0\t\n", safe_div(s->chase_dist_sum, (double)s->chase_samples));
    fprintf(f, "metric\tfielder_speed\t%.3f\t0\t\n", safe_div(s->step_sum, (double)s->step_frames) * TICKS_PER_SECOND);
    fprintf(f, "metric\tthrow_peak_mean_m\t%.3f\t0\t\n", safe_div(s->throw_peak_sum, (double)s->throws_tracked));
    fprintf(f, "metric\tthrow_peak_max_m\t%.2f\t0\t\n", (double)s->throw_peak_max);
    fprintf(
        f, "metric\tthrows_over_6m_pct\t%.2f\t0\t\n", safe_pct((double)s->throws_over_6m, (double)s->throws_tracked)
    );
    fprintf(
        f, "metric\trun_backwards_pct\t%.3f\t0\t\n", safe_pct((double)s->run_backwards_ticks, (double)s->run_ticks)
    );
    fprintf(f, "metric\trun_sideways_pct\t%.3f\t0\t\n", safe_pct((double)s->run_sideways_ticks, (double)s->run_ticks));
    if (s->contest_pairs > 0) {
        fprintf(
            f, "metric\tcontest_kotiutus_pct\t%.2f\t0\t\n", safe_pct((double)s->contest_runs, (double)s->contest_pairs)
        );
    }
    fprintf(f, "metric\tticks_per_match\t%.1f\t0\t\n", safe_div((double)s->total_frames, m));

    fclose(f);
}

static void print_report(const BalanceConfig* cfg, const BalanceStats* s, double elapsed_s)
{
    const double m = (double)s->matches;
    const double reg_sd = (s->matches > 1) ? sqrt(s->reg_runs_m2 / (double)(s->matches - 1)) : 0.0;
    const double reg_sem = (s->matches > 0) ? reg_sd / sqrt(m) : 0.0;
    const double reg_ci95 = 1.96 * reg_sem;
    const double swings = (double)(s->contacts + s->whiffs);
    const double third_resolved = (double)(s->scored_from_3rd + s->out_from_3rd + s->wound_from_3rd);
    const double third_stranded = (double)s->reached_3rd - third_resolved;

    printf(
        "\nPNB balance report — %ld matches (%d-inning periods, seed %u, %.1fs)\n", s->matches, cfg->innings_per_period,
        cfg->seed, elapsed_s
    );
    if (cfg->team0 >= 0) {
        printf("  sides: club %d vs club %d", cfg->team0, cfg->team1);
    } else {
        printf("  sides: rotating all 12 clubs");
    }
    if (cfg->speed[0] || cfg->speed[1] || cfg->power[0] || cfg->power[1]) {
        printf(
            "  | overrides: team0(spd=%d,pow=%d) team1(spd=%d,pow=%d) [0=roster]", cfg->speed[0], cfg->power[0],
            cfg->speed[1], cfg->power[1]
        );
    }
    printf("\n\n");

    printf("  %-34s %14s   %s\n", "Scoring & outcomes", "measured", "reference");
    printf("  ------------------------------------------------------------------------\n");
    printf(
        "  %-34s %6.2f ± %-5.2f   ~11.0 (men's Superpesis, both teams)\n", "Runs / match (regulation, 95% CI)",
        s->reg_runs_mean, reg_ci95
    );
    printf(
        "  %-34s %6.2f  [%ld..%ld]   chance / match spread\n", "  SD and [min..max]", reg_sd, s->reg_runs_min,
        s->reg_runs_max
    );
    printf(
        "  %-34s %14.2f   incl. super inning & contest\n", "Runs / match (total)",
        safe_div((double)s->total_runs_sum, m)
    );
    printf(
        "  %-34s %14.3f   %.2f (Season model)\n", "Runs / team-inning (regulation)",
        safe_div((double)s->reg_runs_sum, (double)s->reg_team_innings), (double)SEASON_RUNS_PER_TEAM_INNING
    );
    printf("  %-34s %14.2f\n", "Runs of honor (kunnarit) / match", safe_div((double)s->kunnarit_sum, m));
    printf(
        "  %-34s %6.2f vs %-5.2f   team0 vs team1\n", "Regulation runs / match by side",
        safe_div((double)s->reg_team0_runs, m), safe_div((double)s->reg_team1_runs, m)
    );
    printf(
        "  %-34s %4.1f%% / %4.1f%% / %4.1f%%  team0 / team1 / tied\n", "Regulation periods won",
        safe_pct((double)s->team0_periods_won, (double)s->reg_periods_total),
        safe_pct((double)s->team1_periods_won, (double)s->reg_periods_total),
        safe_pct((double)s->periods_tied, (double)s->reg_periods_total)
    );
    printf(
        "  %-34s %13.1f%%   team0 share of %ld decided\n", "Match win rate (team0)",
        safe_pct((double)s->team0_matches_won, (double)s->matches_decided), s->matches_decided
    );
    printf(
        "  %-34s %13.1f%%   %.1f%% super, %.1f%% contest%s\n", "Scoreless periods",
        safe_pct((double)s->reg_periods_scoreless, (double)s->reg_periods_total),
        safe_pct((double)s->super_innings_reached, m), safe_pct((double)s->contests_reached, m),
        s->contests_capped > 0 ? " (some capped)" : ""
    );
    if (s->contests_capped > 0) {
        printf(
            "  %-34s %14ld   hit %d-step tiebreak cap\n", "  Uncapped-tie contests stopped", s->contests_capped,
            BALANCE_MAX_STEPS
        );
    }

    printf("\n  %-34s %14s   %s\n", "Base reaching & advancement", "measured", "detail");
    printf("  ------------------------------------------------------------------------\n");
    printf("  %-34s %14.1f\n", "At-bats / match", safe_div((double)s->at_bats, m));
    printf(
        "  %-34s %14.1f   %.1f%% of at-bats\n", "Reached 1st / match", safe_div((double)s->reached_1st, m),
        safe_pct((double)s->reached_1st, (double)s->at_bats)
    );
    printf(
        "  %-34s %14.1f   %.1f%% of 1st-base runners\n", "Reached 2nd / match", safe_div((double)s->reached_2nd, m),
        safe_pct((double)s->reached_2nd, (double)s->reached_1st)
    );
    printf(
        "  %-34s %14.1f   %.1f%% of 2nd-base runners\n", "Reached 3rd / match", safe_div((double)s->reached_3rd, m),
        safe_pct((double)s->reached_3rd, (double)s->reached_2nd)
    );
    printf(
        "  %-34s %13.1f%%   out %.1f%%, wound %.1f%%, strand %.1f%%\n", "Scored from 3rd",
        safe_pct((double)s->scored_from_3rd, (double)s->reached_3rd),
        safe_pct((double)s->out_from_3rd, (double)s->reached_3rd),
        safe_pct((double)s->wound_from_3rd, (double)s->reached_3rd),
        safe_pct(third_stranded > 0.0 ? third_stranded : 0.0, (double)s->reached_3rd)
    );

    // The judge's own numbers (src/game/ai/play_judge.h), as these matches would have them: a runner on third is worth
    // how often he scores, one on second how often he gets to third times that, and one on first likewise.
    const double at_third = safe_div((double)s->scored_from_3rd, (double)s->reached_3rd);
    const double at_second = at_third * safe_div((double)s->reached_3rd, (double)s->reached_2nd);
    const double at_first = at_second * safe_div((double)s->reached_2nd, (double)s->reached_1st);
    printf(
        "  %-34s %5.2f, %.2f, %.2f   on 1st, 2nd, 3rd\n", "Worth of a runner, in runs", at_first, at_second, at_third
    );

    printf("\n  %-34s %14s   %s\n", "Pitching, batting & hits through", "measured", "detail");
    printf("  ------------------------------------------------------------------------\n");
    printf(
        "  %-34s %14.1f   %.1f balls, %.1f walk offers\n", "Pitches / match", safe_div((double)s->pitches, m),
        safe_div((double)s->balls_called, m), safe_div((double)s->walk_offers, m)
    );
    printf(
        "  %-34s %14.1f   %.1f%% of swings\n", "Contacts / match", safe_div((double)s->contacts, m),
        safe_pct((double)s->contacts, swings)
    );
    printf(
        "  %-34s %13.1f%%   %.1f / match\n", "Laiton (foul) / contact", safe_pct((double)s->fouls, (double)s->contacts),
        safe_div((double)s->fouls, m)
    );
    printf(
        "  %-34s %13.1f%%   %.1f / match, %.1f wounds / match\n", "Koppi (fly catch) / contact",
        safe_pct((double)s->koppi_catches, (double)s->contacts), safe_div((double)s->koppi_catches, m),
        safe_div((double)s->wounds, m)
    );
    printf(
        "  %-34s %14.2f   %.1f%% of fair bounced hits\n", "Hits through (läpilyönti) / match",
        safe_div((double)s->breakthroughs, m), safe_pct((double)s->breakthroughs, (double)s->fair_hits)
    );

    printf("\n  %-34s %14s   %s\n", "Fielding & pace", "measured", "detail");
    printf("  ------------------------------------------------------------------------\n");
    printf(
        "  %-34s %14.1f   %.1f throws / match\n", "Outs / match", safe_div((double)s->outs, m),
        safe_div((double)s->throws, m)
    );
    printf(
        "  %-34s %13.2fs   max %.2fs (%.1f frames mean)\n", "Loose-ball recovery time",
        safe_div((double)s->recovery_frames_sum, (double)s->recoveries) / TICKS_PER_SECOND,
        (double)s->recovery_frames_max / TICKS_PER_SECOND,
        safe_div((double)s->recovery_frames_sum, (double)s->recoveries)
    );
    printf(
        "  %-34s %14.2f   controlled fielder speed %.2f / s\n", "Mean chase distance",
        safe_div(s->chase_dist_sum, (double)s->chase_samples),
        safe_div(s->step_sum, (double)s->step_frames) * TICKS_PER_SECOND
    );
    printf(
        "  %-34s %12.2f m   max %.2f m, %.1f%% > 6 m\n", "Defensive throw peak height",
        safe_div(s->throw_peak_sum, (double)s->throws_tracked), (double)s->throw_peak_max,
        safe_pct((double)s->throws_over_6m, (double)s->throws_tracked)
    );
    printf(
        "  %-34s %13.2f%%   %.2f%% sideways (30..90 deg)\n", "Running facing >90 deg off vel",
        safe_pct((double)s->run_backwards_ticks, (double)s->run_ticks),
        safe_pct((double)s->run_sideways_ticks, (double)s->run_ticks)
    );
    if (s->contest_pairs > 0) {
        printf(
            "  %-34s %13.1f%%   %ld / %ld pairs (standalone contests)\n", "Contest kotiuttaminen",
            safe_pct((double)s->contest_runs, (double)s->contest_pairs), s->contest_runs, s->contest_pairs
        );
    }
    printf(
        "  %-34s %14.0f   %.1f min play @ 50 Hz\n", "Ticks / match", safe_div((double)s->total_frames, m),
        safe_div((double)s->total_frames, m) / (TICKS_PER_SECOND * 60.0)
    );
    printf("\n");
}

static void stats_merge_match(BalanceStats* dst, const BalanceStats* src)
{
    stats_record_reg_runs(dst, src->reg_runs_sum);
    dst->reg_team_innings += src->reg_team_innings;
    dst->total_team_innings += src->total_team_innings;
    dst->total_runs_sum += src->total_runs_sum;
    dst->reg_team0_runs += src->reg_team0_runs;
    dst->reg_team1_runs += src->reg_team1_runs;
    dst->kunnarit_sum += src->kunnarit_sum;
    dst->reg_periods_total += src->reg_periods_total;
    dst->reg_periods_scoreless += src->reg_periods_scoreless;
    dst->team0_periods_won += src->team0_periods_won;
    dst->team1_periods_won += src->team1_periods_won;
    dst->periods_tied += src->periods_tied;
    dst->team0_matches_won += src->team0_matches_won;
    dst->matches_decided += src->matches_decided;
    dst->super_innings_reached += src->super_innings_reached;
    dst->contests_reached += src->contests_reached;
    dst->contests_capped += src->contests_capped;
    dst->pitches += src->pitches;
    for (int b = 0; b < 3; b++)
        dst->pitch_height_bins[b] += src->pitch_height_bins[b];
    dst->balls_called += src->balls_called;
    dst->strikes_called += src->strikes_called;
    dst->contacts += src->contacts;
    dst->whiffs += src->whiffs;
    dst->koppi_catches += src->koppi_catches;
    dst->fouls += src->fouls;
    dst->wounds += src->wounds;
    dst->outs += src->outs;
    dst->throws += src->throws;
    dst->reached_1st += src->reached_1st;
    dst->reached_2nd += src->reached_2nd;
    dst->reached_3rd += src->reached_3rd;
    dst->ran_from_3rd += src->ran_from_3rd;
    dst->scored_from_3rd += src->scored_from_3rd;
    dst->out_from_3rd += src->out_from_3rd;
    dst->wound_from_3rd += src->wound_from_3rd;
    dst->at_bats += src->at_bats;
    dst->fair_hits += src->fair_hits;
    dst->breakthroughs += src->breakthroughs;
    dst->walk_offers += src->walk_offers;
    dst->recoveries += src->recoveries;
    dst->recovery_frames_sum += src->recovery_frames_sum;
    if (src->recovery_frames_max > dst->recovery_frames_max) dst->recovery_frames_max = src->recovery_frames_max;
    dst->chase_samples += src->chase_samples;
    dst->chase_dist_sum += src->chase_dist_sum;
    dst->step_frames += src->step_frames;
    dst->step_sum += src->step_sum;
    dst->throws_tracked += src->throws_tracked;
    dst->throws_over_6m += src->throws_over_6m;
    dst->throw_peak_sum += src->throw_peak_sum;
    if (src->throw_peak_max > dst->throw_peak_max) dst->throw_peak_max = src->throw_peak_max;
    dst->run_ticks += src->run_ticks;
    dst->run_backwards_ticks += src->run_backwards_ticks;
    dst->run_sideways_ticks += src->run_sideways_ticks;
    dst->total_frames += src->total_frames;
}

static int run_match_job(int m, void* out_item, FILE* play_log, void* ctx)
{
    const BalanceConfig* cfg = (const BalanceConfig*)ctx;
    const int has_overrides = cfg->speed[0] || cfg->speed[1] || cfg->power[0] || cfg->power[1];
    BalanceStats* s = (BalanceStats*)out_item;
    stats_init(s);

    const int club0 = (cfg->team0 >= 0) ? cfg->team0 : (m % 12);
    const int club1 = (cfg->team1 >= 0) ? cfg->team1 : ((club0 + 1 + (m * 5) % 11) % 12);
    const unsigned int match_seed = cfg->seed + (unsigned int)m * 7919u;

    GameSetup setup;
    sim_make_normal_setup(&setup, club0, club1, CONTROL_AI, CONTROL_AI);
    setup.half_innings_in_period = 2 * cfg->innings_per_period;
    setup.plays_first = m & 1;

    SimGame* g = sim_create(&setup, match_seed);
    if (!g) {
        fprintf(stderr, "error: sim_create failed at match %d (seed %u)\n", m, match_seed);
        return 1;
    }
    if (cfg->has_level) {
        const AIMindDials d = ai_dials_for_level(cfg->level);
        g->state->ai_controller->minds[0].dials = d;
        g->state->ai_controller->minds[1].dials = d;
    }

    TeamData override_rosters[2];
    PlayerData override_players[2][ROSTER_SIZE];
    if (has_overrides) {
        apply_rating_overrides(g, cfg, club0, club1, override_rosters, override_players);
    }

    InvariantObserver inv;
    RegulationObservers reg;
    invariant_observer_init(&inv, BALANCE_STALL_LIMIT);
    regulation_observers_init(&reg, play_log, m);
    sim_attach(g, invariant_observer_hook, &inv);
    sim_attach(g, regulation_observers_hook, &reg);

    const MatchPlayResult res = play_match_to_end(g, cfg->skip_walks, cfg->regulation_only);
    if (res == MATCH_PLAY_FAILED || g->failed) {
        fprintf(
            stderr, "error: match %d (clubs %d vs %d, seed %u, period %d) failed at frame %ld: %s\n", m, club0, club1,
            match_seed, g->state->rules->scoreboard.period, g->frame,
            g->failed ? g->fail_reason : "did not finish within budget"
        );
        if (has_overrides) {
            g->state->match_rosters = g->state->catalog.teams;
            g->state->match_roster_count = g->state->catalog.count;
        }
        sim_destroy(g);
        return 1;
    }

    const GameRecord* rec =
        (res == MATCH_PLAY_FINISHED) ? &g->state->game_conclusion->record : &g->state->rules->record;

    const int p0_t0 = game_record_completed_runs(rec, 0, 0);
    const int p0_t1 = game_record_completed_runs(rec, 0, 1);
    const int p1_t0 = game_record_completed_runs(rec, 1, 0);
    const int p1_t1 = game_record_completed_runs(rec, 1, 1);
    const long reg_t0 = (long)p0_t0 + (long)p1_t0;
    const long reg_t1 = (long)p0_t1 + (long)p1_t1;
    const long reg_runs = reg_t0 + reg_t1;

    stats_record_reg_runs(s, reg_runs);
    s->reg_team0_runs += reg_t0;
    s->reg_team1_runs += reg_t1;
    s->reg_team_innings += 4L * cfg->innings_per_period;
    s->total_team_innings += 4L * cfg->innings_per_period;

    long match_total_runs = reg_runs;
    const int reached_super = (res == MATCH_PLAY_FINISHED) ? (g->state->game_conclusion->final_period >= 2)
                                                           : (g->state->rules->scoreboard.period >= 2);
    const int reached_contest = (res == MATCH_PLAY_FINISHED) ? (g->state->game_conclusion->final_period >= 3)
                                                             : (g->state->rules->scoreboard.period >= 4);
    if (reached_super) {
        s->super_innings_reached++;
        match_total_runs += game_record_completed_runs(rec, 2, 0) + game_record_completed_runs(rec, 2, 1);
        s->total_team_innings += 2;
    }
    if (reached_contest) {
        s->contests_reached++;
        match_total_runs += game_record_completed_runs(rec, 3, 0) + game_record_completed_runs(rec, 3, 1);
    }
    if (res == MATCH_PLAY_CONTEST_CAPPED) s->contests_capped++;
    s->total_runs_sum += match_total_runs;

    const int p_t0[2] = {p0_t0, p1_t0};
    const int p_t1[2] = {p0_t1, p1_t1};
    for (int p = 0; p < 2; p++) {
        s->reg_periods_total++;
        if (p_t0[p] == 0 && p_t1[p] == 0) s->reg_periods_scoreless++;
        if (p_t0[p] > p_t1[p]) {
            s->team0_periods_won++;
        } else if (p_t1[p] > p_t0[p]) {
            s->team1_periods_won++;
        } else {
            s->periods_tied++;
        }
    }
    if (res == MATCH_PLAY_FINISHED) {
        s->matches_decided++;
        if (g->state->game_conclusion->winner == 0) s->team0_matches_won++;
    }

    for (int t = 0; t < 2; t++) {
        for (int p = 0; p < ROSTER_SIZE; p++) {
            s->kunnarit_sum += rec->lines[t][p].kunnarit;
        }
    }

    s->pitches += reg.box.pitches;
    for (int b = 0; b < 3; b++)
        s->pitch_height_bins[b] += reg.box.pitch_height_bins[b];
    s->balls_called += reg.box.balls_called;
    s->strikes_called += reg.box.strikes_called;
    s->contacts += reg.box.contacts;
    s->whiffs += reg.box.whiffs;
    s->koppi_catches += reg.box.koppi_catches;
    s->fouls += reg.box.fouls;
    s->wounds += reg.box.wounds;
    s->outs += reg.box.outs_made;
    s->throws += reg.box.throws;
    s->reached_1st += reg.box.reached_base;
    s->reached_2nd += reg.box.reached_second;
    s->reached_3rd += reg.box.reached_third;
    s->ran_from_3rd += reg.box.ran_from_third;
    s->scored_from_3rd += reg.box.scored_from_third;
    s->out_from_3rd += reg.box.out_from_third;
    s->wound_from_3rd += reg.box.wound_from_third;
    s->at_bats += reg.sel.at_bats;
    s->fair_hits += reg.extra.fair_hits;
    s->breakthroughs += reg.extra.breakthroughs;
    s->walk_offers += reg.extra.walk_offers;

    s->recoveries += reg.fld.recoveries;
    s->recovery_frames_sum += reg.fld.recovery_frames_sum;
    if (reg.fld.recovery_frames_max > s->recovery_frames_max) s->recovery_frames_max = reg.fld.recovery_frames_max;
    s->chase_samples += reg.fld.chase_samples;
    s->chase_dist_sum += reg.fld.chase_dist_sum;
    flush_play_log_entry(&reg.extra, g->state->rules);
    s->step_frames += reg.fld.step_frames;
    s->step_sum += reg.fld.step_sum;
    s->throws_tracked += reg.extra.throws_tracked;
    s->throws_over_6m += reg.extra.throws_over_6m;
    s->throw_peak_sum += reg.extra.throw_peak_sum;
    if (reg.extra.throw_peak_max > s->throw_peak_max) s->throw_peak_max = reg.extra.throw_peak_max;
    s->run_ticks += reg.extra.run_ticks;
    s->run_backwards_ticks += reg.extra.run_backwards_ticks;
    s->run_sideways_ticks += reg.extra.run_sideways_ticks;
    s->total_frames += g->frame;

    if (has_overrides) {
        g->state->match_rosters = g->state->catalog.teams;
        g->state->match_roster_count = g->state->catalog.count;
    }
    sim_destroy(g);
    return 0;
}

typedef struct {
    long runs;
    long pairs;
} ContestOutcome;

static int run_contest_job(int c, void* out_item, FILE* log_out, void* ctx)
{
    (void)log_out;
    const BalanceConfig* cfg = (const BalanceConfig*)ctx;
    const int has_overrides = cfg->speed[0] || cfg->speed[1] || cfg->power[0] || cfg->power[1];
    ContestOutcome* out = (ContestOutcome*)out_item;
    *out = (ContestOutcome){0, 0};

    const int club0 = (cfg->team0 >= 0) ? cfg->team0 : (c % 12);
    const int club1 = (cfg->team1 >= 0) ? cfg->team1 : ((club0 + 1 + (c * 5) % 11) % 12);
    const unsigned int c_seed = cfg->seed + 500000u + (unsigned int)c * 7919u;

    GameSetup setup;
    fixture_create_homerun_contest(&setup, club0, club1, CONTROL_AI, CONTROL_AI);
    setup.plays_first = c & 1;

    SimGame* g = sim_create(&setup, c_seed);
    if (!g) {
        fprintf(stderr, "error: contest sim_create failed at %d\n", c);
        return 1;
    }
    if (cfg->has_level) {
        const AIMindDials d = ai_dials_for_level(cfg->level);
        g->state->ai_controller->minds[0].dials = d;
        g->state->ai_controller->minds[1].dials = d;
    }
    TeamData override_rosters[2];
    PlayerData override_players[2][ROSTER_SIZE];
    if (has_overrides) {
        apply_rating_overrides(g, cfg, club0, club1, override_rosters, override_players);
    }
    InvariantObserver inv;
    invariant_observer_init(&inv, BALANCE_STALL_LIMIT);
    sim_attach(g, invariant_observer_hook, &inv);

    if (cfg->skip_walks && g->state->match->return_play.kind == RETURN_ENTRANCE) {
        if (!sim_skip_walk_out(g)) {
            sim_destroy(g);
            return 1;
        }
    }
    if (sim_run_until(g, sim_pred_left_game_screen, BALANCE_FRAME_BUDGET) < 0 || g->failed) {
        fprintf(stderr, "error: contest %d failed at frame %ld\n", c, g->frame);
        sim_destroy(g);
        return 1;
    }
    const GameRecord* rec =
        (g->menu.mode == MENU_ENTRY_GAME_OVER) ? &g->state->game_conclusion->record : &g->state->rules->record;
    if (rec->phase_count > 0) {
        out->runs = game_record_phase_runs(&rec->phases[0], 0) + game_record_phase_runs(&rec->phases[0], 1);
        out->pairs = 10;
    }
    if (has_overrides) {
        g->state->match_rosters = g->state->catalog.teams;
        g->state->match_roster_count = g->state->catalog.count;
    }
    sim_destroy(g);
    return 0;
}

int main(int argc, char** argv)
{
    BalanceConfig cfg;
    const int parsed = parse_args(argc, argv, &cfg);
    if (parsed == 2) return 0;
    if (parsed == 0) return 2;

    BalanceStats stats;
    stats_init(&stats);

    FILE* play_log = NULL;
    if (cfg.play_log_path) {
        play_log = fopen(cfg.play_log_path, "w");
        if (!play_log) {
            fprintf(stderr, "error: could not open '%s' for writing\n", cfg.play_log_path);
            return 1;
        }
        fprintf(
            play_log, "match\tperiod\tinning\touts\trunners\tspeed_mps\theading_deg\tloft_deg\tbounce_x\tbounce_z\t"
                      "best_post\tbest_meet_s\tmargin_2nd_s\tthrow_target\tthrow_peak_m\tkoppi\tlaiton\touts_gained\t"
                      "wounds_gained\truns_scored\n"
        );
    }

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    BalanceStats* per_match = (BalanceStats*)calloc((size_t)cfg.matches, sizeof(BalanceStats));
    if (!per_match) {
        if (play_log) fclose(play_log);
        return 1;
    }
    if (!balance_run_parallel(
            cfg.matches, cfg.workers, sizeof(BalanceStats), per_match, play_log, run_match_job, &cfg
        )) {
        free(per_match);
        if (play_log) fclose(play_log);
        return 1;
    }
    for (int m = 0; m < cfg.matches; m++) {
        stats_merge_match(&stats, &per_match[m]);
    }
    free(per_match);

    if (cfg.contest_matches > 0) {
        ContestOutcome* contests = (ContestOutcome*)calloc((size_t)cfg.contest_matches, sizeof(ContestOutcome));
        if (!contests) {
            if (play_log) fclose(play_log);
            return 1;
        }
        if (!balance_run_parallel(
                cfg.contest_matches, cfg.workers, sizeof(ContestOutcome), contests, NULL, run_contest_job, &cfg
            )) {
            free(contests);
            if (play_log) fclose(play_log);
            return 1;
        }
        for (int c = 0; c < cfg.contest_matches; c++) {
            stats.contest_runs += contests[c].runs;
            stats.contest_pairs += contests[c].pairs;
        }
        free(contests);
    }

    if (play_log) fclose(play_log);

    clock_gettime(CLOCK_MONOTONIC, &t1);
    const double elapsed_s = (double)(t1.tv_sec - t0.tv_sec) + 1e-9 * (double)(t1.tv_nsec - t0.tv_nsec);

    print_report(&cfg, &stats, elapsed_s);
    if (cfg.out_path) {
        write_tsv_report(cfg.out_path, &cfg, &stats, elapsed_s);
    }
    return 0;
}
