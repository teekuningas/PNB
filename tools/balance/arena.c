/*
    arena.c — swapped-seed head-to-head AI arena tool.

    Matches two AI dial configurations (A vs B) over paired seeds: each seed is played twice with
    the exact same clubs and RNG split, swapping which side A and B control. Pairing cancels club
    strength, hutunkeitto order, and seed variance (identical sides score 0.00 ± 0.00).

    Compiled by `make check` beside balance_report so it never drifts from the engine.
*/

#include "ai/ai_memory.h"
#include "game_record.h"
#include "parallel.h"
#include "sim_harness.h"
#include "sim_observers.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ARENA_DEFAULT_PAIRS 40
#define ARENA_DEFAULT_MAX_TICKS 400000L
#define ARENA_MAX_STEPS 24
#define ARENA_STALL_LIMIT 20000L

typedef struct {
    int pairs;
    int workers;
    unsigned int seed;
    int team0; // -1 = rotate across all 12 clubs
    int team1;
    int innings_per_period;
    long max_ticks;
    int regulation_only;
    int with_walks;
    const char* name_a;
    const char* name_b;
    AIMindDials side_a;
    AIMindDials side_b;
} ArenaConfig;

typedef struct {
    int failed;
    int capped;
    int reg_runs[2];
    int winner; // 0, 1, or -1 if undecided / regulation-only
    long ticks;
} LegResult;

typedef struct {
    long pairs_done;
    double diff_mean; // paired per-match regulation run margin: (A - B)
    double diff_m2;
    long reg_runs_a;
    long reg_runs_b;
    long wins_a;
    long wins_b;
    long ties;
    long total_ticks;
    long max_ticks_seen;
    long capped_legs;
    long failed_legs;
} ArenaStats;

static void print_usage(const char* prog)
{
    fprintf(
        stderr,
        "Usage: %s [options]\n"
        "  --pairs N           Swapped-seed pairs to play (2*N matches; default: %d)\n"
        "  --workers N         Parallel worker processes (default: CPU cores)\n"
        "  --seed S            First pair RNG seed (default: 1)\n"
        "  --teams C0,C1       Fixed club indices 0..11 (default: rotate all 12 clubs)\n"
        "  --innings N         Innings per period (1..4; default: 4)\n"
        "  --max-ticks T       Per-match tick cap (default: %ld)\n"
        "  --regulation-only   Stop after regulation periods 0 and 1\n"
        "  --with-walks        Play opening walk-outs instead of skipping them\n"
        "  --a-name STR        Display label for side A (default: A)\n"
        "  --b-name STR        Display label for side B (default: B)\n"
        "  --a-level LVL       Side A preset: easy, hard, master\n"
        "  --b-level LVL       Side B preset: easy, hard, master\n"
        "  --a-robot BOT       Side A fixed-plan robot: spam-left, spam-right, bunt, deep, low, tolppa, edges, "
        "greedy-lead, always-pickoff, always-wrong\n"
        "  --b-robot BOT       Side B fixed-plan robot: spam-left, spam-right, bunt, deep, low, tolppa, edges, "
        "greedy-lead, always-pickoff, always-wrong\n"
        "  --a-thought N       Side A ticks between two pictured hits (default: the level's)\n"
        "  --a-sight F         Side A per-play sight error >= 0 (default: 0.0)\n"
        "  --a-memory F        Side A hit-memory decay rate >= 0 (0 = off)\n"
        "  --a-throw-delay N   Side A post-catch throw decision pause in ticks (default: 0)\n"
        "  --b-thought N       Side B ticks between two pictured hits (default: the level's)\n"
        "  --b-sight F         Side B per-play sight error >= 0 (default: 0.0)\n"
        "  --b-memory F        Side B hit-memory decay rate >= 0 (0 = off)\n"
        "  --b-throw-delay N   Side B post-catch throw decision pause in ticks (default: 0)\n",
        prog, ARENA_DEFAULT_PAIRS, ARENA_DEFAULT_MAX_TICKS
    );
}

static int parse_level(const char* val, AIMindDials* out, const char** name)
{
    if (strcmp(val, "easy") == 0) {
        *out = ai_dials_for_level(AI_LEVEL_EASY);
        *name = "Easy";
        return 1;
    }
    if (strcmp(val, "hard") == 0) {
        *out = ai_dials_for_level(AI_LEVEL_HARD);
        *name = "Hard";
        return 1;
    }
    if (strcmp(val, "master") == 0) {
        *out = ai_dials_for_level(AI_LEVEL_MASTER);
        *name = "Master";
        return 1;
    }
    return 0;
}

static int parse_robot(const char* val, AIRobotMode* out)
{
    if (strcmp(val, "none") == 0) {
        *out = AI_ROBOT_NONE;
        return 1;
    }
    if (strcmp(val, "spam-left") == 0) {
        *out = AI_ROBOT_SPAM_LEFT;
        return 1;
    }
    if (strcmp(val, "spam-right") == 0) {
        *out = AI_ROBOT_SPAM_RIGHT;
        return 1;
    }
    if (strcmp(val, "bunt") == 0) {
        *out = AI_ROBOT_ALWAYS_BUNT;
        return 1;
    }
    if (strcmp(val, "deep") == 0) {
        *out = AI_ROBOT_SPAM_DEEP;
        return 1;
    }
    if (strcmp(val, "low") == 0) {
        *out = AI_ROBOT_ALWAYS_LOW;
        return 1;
    }
    if (strcmp(val, "tolppa") == 0) {
        *out = AI_ROBOT_ALWAYS_TOLPPA;
        return 1;
    }
    if (strcmp(val, "edges") == 0) {
        *out = AI_ROBOT_ALWAYS_EDGES;
        return 1;
    }
    if (strcmp(val, "greedy-lead") == 0) {
        *out = AI_ROBOT_GREEDY_LEAD;
        return 1;
    }
    if (strcmp(val, "always-pickoff") == 0) {
        *out = AI_ROBOT_ALWAYS_PICKOFF;
        return 1;
    }
    if (strcmp(val, "always-wrong") == 0) {
        *out = AI_ROBOT_ALWAYS_WRONG;
        return 1;
    }
    return 0;
}

static int parse_nonneg_float(const char* val, float* out)
{
    char* end = NULL;
    float v = strtof(val, &end);
    if (!end || *end != '\0' || v < 0.0f) return 0;
    *out = v;
    return 1;
}

static int parse_nonneg_int(const char* val, int* out)
{
    char* end = NULL;
    long v = strtol(val, &end, 10);
    if (!end || *end != '\0' || v < 0) return 0;
    *out = (int)v;
    return 1;
}

static int parse_pos_int(const char* val, int* out)
{
    char* end = NULL;
    long v = strtol(val, &end, 10);
    if (!end || *end != '\0' || v < 1) return 0;
    *out = (int)v;
    return 1;
}

static int parse_args(int argc, char** argv, ArenaConfig* cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->pairs = ARENA_DEFAULT_PAIRS;
    cfg->workers = balance_default_workers();
    cfg->seed = 1u;
    cfg->team0 = -1;
    cfg->team1 = -1;
    cfg->innings_per_period = 4;
    cfg->max_ticks = ARENA_DEFAULT_MAX_TICKS;
    cfg->name_a = "A";
    cfg->name_b = "B";
    cfg->side_a = ai_default_dials();
    cfg->side_b = ai_default_dials();

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 2;
        } else if (strcmp(argv[i], "--pairs") == 0 && i + 1 < argc) {
            if (!parse_pos_int(argv[++i], &cfg->pairs)) {
                fprintf(stderr, "error: --pairs must be >= 1\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--workers") == 0 && i + 1 < argc) {
            if (!parse_pos_int(argv[++i], &cfg->workers) || cfg->workers > BALANCE_MAX_WORKERS) {
                fprintf(stderr, "error: --workers must be 1..%d\n", BALANCE_MAX_WORKERS);
                return 0;
            }
        } else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            cfg->seed = (unsigned int)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--teams") == 0 && i + 1 < argc) {
            int c0 = -1, c1 = -1;
            if (sscanf(argv[++i], "%d,%d", &c0, &c1) != 2 || c0 < 0 || c0 >= 12 || c1 < 0 || c1 >= 12) {
                fprintf(stderr, "error: --teams expects C0,C1 in 0..11\n");
                return 0;
            }
            cfg->team0 = c0;
            cfg->team1 = c1;
        } else if (strcmp(argv[i], "--innings") == 0 && i + 1 < argc) {
            if (!parse_pos_int(argv[++i], &cfg->innings_per_period) || cfg->innings_per_period > 4) {
                fprintf(stderr, "error: --innings must be 1..4\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--max-ticks") == 0 && i + 1 < argc) {
            char* end = NULL;
            long v = strtol(argv[++i], &end, 10);
            if (!end || *end != '\0' || v < 1000L) {
                fprintf(stderr, "error: --max-ticks must be >= 1000\n");
                return 0;
            }
            cfg->max_ticks = v;
        } else if (strcmp(argv[i], "--regulation-only") == 0) {
            cfg->regulation_only = 1;
        } else if (strcmp(argv[i], "--with-walks") == 0) {
            cfg->with_walks = 1;
        } else if (strcmp(argv[i], "--a-name") == 0 && i + 1 < argc) {
            cfg->name_a = argv[++i];
        } else if (strcmp(argv[i], "--b-name") == 0 && i + 1 < argc) {
            cfg->name_b = argv[++i];
        } else if (strcmp(argv[i], "--a-level") == 0 && i + 1 < argc) {
            if (!parse_level(argv[++i], &cfg->side_a, &cfg->name_a)) {
                fprintf(stderr, "error: --a-level expects easy, hard, or master\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--b-level") == 0 && i + 1 < argc) {
            if (!parse_level(argv[++i], &cfg->side_b, &cfg->name_b)) {
                fprintf(stderr, "error: --b-level expects easy, hard, or master\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--a-robot") == 0 && i + 1 < argc) {
            if (!parse_robot(argv[++i], &cfg->side_a.robot)) {
                fprintf(stderr, "error: unknown --a-robot value\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--b-robot") == 0 && i + 1 < argc) {
            if (!parse_robot(argv[++i], &cfg->side_b.robot)) {
                fprintf(stderr, "error: unknown --b-robot value\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--a-thought") == 0 && i + 1 < argc) {
            if (!parse_pos_int(argv[++i], &cfg->side_a.thought_ticks)) {
                fprintf(stderr, "error: --a-thought must be >= 1\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--a-sight") == 0 && i + 1 < argc) {
            if (!parse_nonneg_float(argv[++i], &cfg->side_a.sight_error)) {
                fprintf(stderr, "error: --a-sight must be >= 0\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--a-memory") == 0 && i + 1 < argc) {
            if (!parse_nonneg_float(argv[++i], &cfg->side_a.memory_decay)) {
                fprintf(stderr, "error: --a-memory must be >= 0\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--a-throw-delay") == 0 && i + 1 < argc) {
            if (!parse_nonneg_int(argv[++i], &cfg->side_a.throw_delay_ticks)) {
                fprintf(stderr, "error: --a-throw-delay must be >= 0\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--b-thought") == 0 && i + 1 < argc) {
            if (!parse_pos_int(argv[++i], &cfg->side_b.thought_ticks)) {
                fprintf(stderr, "error: --b-thought must be >= 1\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--b-sight") == 0 && i + 1 < argc) {
            if (!parse_nonneg_float(argv[++i], &cfg->side_b.sight_error)) {
                fprintf(stderr, "error: --b-sight must be >= 0\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--b-memory") == 0 && i + 1 < argc) {
            if (!parse_nonneg_float(argv[++i], &cfg->side_b.memory_decay)) {
                fprintf(stderr, "error: --b-memory must be >= 0\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--b-throw-delay") == 0 && i + 1 < argc) {
            if (!parse_nonneg_int(argv[++i], &cfg->side_b.throw_delay_ticks)) {
                fprintf(stderr, "error: --b-throw-delay must be >= 0\n");
                return 0;
            }
        } else {
            fprintf(stderr, "error: unknown or incomplete option '%s'\n", argv[i]);
            print_usage(argv[0]);
            return 0;
        }
    }
    return 1;
}

static LegResult play_leg(
    unsigned int seed, int club0, int club1, const ArenaConfig* cfg, AIMindDials team0_dials, AIMindDials team1_dials
)
{
    LegResult res = {.winner = -1};
    GameSetup setup;
    sim_make_normal_setup(&setup, club0, club1, CONTROL_AI, CONTROL_AI);
    setup.half_innings_in_period = cfg->innings_per_period * 2;

    SimGame* g = sim_create(&setup, seed);
    if (!g) {
        res.failed = 1;
        return res;
    }

    g->state->ai_controller->minds[0].dials = team0_dials;
    g->state->ai_controller->minds[1].dials = team1_dials;

    InvariantObserver inv;
    invariant_observer_init(&inv, ARENA_STALL_LIMIT);
    sim_attach(g, invariant_observer_hook, &inv);

    for (int step = 0; step < ARENA_MAX_STEPS; step++) {
        if (!cfg->with_walks && g->state->match->return_play.kind == RETURN_ENTRANCE) {
            if (!sim_skip_walk_out(g)) {
                res.failed = 1;
                break;
            }
        }
        const long remaining = cfg->max_ticks - g->frame;
        if (remaining <= 0) {
            res.capped = 1;
            break;
        }
        if (sim_run_until(g, sim_pred_left_game_screen, remaining) < 0) {
            if (g->failed) {
                res.failed = 1;
            } else {
                res.capped = 1;
            }
            break;
        }
        if (g->menu.mode == MENU_ENTRY_GAME_OVER) break;
        if (cfg->regulation_only && g->menu.mode != MENU_ENTRY_INTER_PERIOD) break;
        if (!sim_advance_period(g)) {
            res.failed = 1;
            break;
        }
    }

    if (g->failed) res.failed = 1;
    res.ticks = g->frame;

    const GameRecord* rec = &g->state->rules->record;
    res.reg_runs[0] = game_record_completed_runs(rec, 0, 0) + game_record_completed_runs(rec, 1, 0);
    res.reg_runs[1] = game_record_completed_runs(rec, 0, 1) + game_record_completed_runs(rec, 1, 1);

    if (!res.failed && !res.capped && g->menu.mode == MENU_ENTRY_GAME_OVER) {
        res.winner = g->state->game_conclusion->winner;
    }

    sim_destroy(g);
    return res;
}

static void record_pair_diff(ArenaStats* s, double diff)
{
    s->pairs_done++;
    const double delta = diff - s->diff_mean;
    s->diff_mean += delta / (double)s->pairs_done;
    const double delta2 = diff - s->diff_mean;
    s->diff_m2 += delta * delta2;
}

typedef struct {
    LegResult leg1;
    LegResult leg2;
    unsigned int seed;
} PairResult;

static int run_pair_job(int p, void* out_item, FILE* log_out, void* ctx)
{
    (void)log_out;
    const ArenaConfig* cfg = (const ArenaConfig*)ctx;
    PairResult* pr = (PairResult*)out_item;
    pr->seed = cfg->seed + (unsigned int)p;
    const int c0 = (cfg->team0 >= 0) ? cfg->team0 : (p % 12);
    const int c1 = (cfg->team1 >= 0) ? cfg->team1 : ((c0 + 1 + (p / 12) % 11) % 12);
    pr->leg1 = play_leg(pr->seed, c0, c1, cfg, cfg->side_a, cfg->side_b);
    pr->leg2 = play_leg(pr->seed, c0, c1, cfg, cfg->side_b, cfg->side_a);
    return 0;
}

int main(int argc, char** argv)
{
    ArenaConfig cfg;
    const int rc = parse_args(argc, argv, &cfg);
    if (rc == 2) return 0;
    if (rc == 0) return 1;

    ArenaStats s;
    memset(&s, 0, sizeof(s));
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    PairResult* results = (PairResult*)calloc((size_t)cfg.pairs, sizeof(PairResult));
    if (!results) return 1;
    if (!balance_run_parallel(cfg.pairs, cfg.workers, sizeof(PairResult), results, NULL, run_pair_job, &cfg)) {
        fprintf(stderr, "error: arena worker failed\n");
        free(results);
        return 1;
    }

    for (int p = 0; p < cfg.pairs; p++) {
        const unsigned int seed = results[p].seed;
        const LegResult leg1 = results[p].leg1;
        const LegResult leg2 = results[p].leg2;

        const LegResult legs[2] = {leg1, leg2};
        for (int k = 0; k < 2; k++) {
            s.total_ticks += legs[k].ticks;
            if (legs[k].ticks > s.max_ticks_seen) s.max_ticks_seen = legs[k].ticks;
            if (legs[k].failed) {
                s.failed_legs++;
                fprintf(stderr, "error: pair %d leg %d (seed %u) failed\n", p, k + 1, seed);
            }
            if (legs[k].capped) {
                s.capped_legs++;
                fprintf(
                    stderr, "error: pair %d leg %d (seed %u) hit max-ticks cap (%ld)\n", p, k + 1, seed, cfg.max_ticks
                );
            }
        }
        if (leg1.failed || leg1.capped || leg2.failed || leg2.capped) continue;

        const int a1 = leg1.reg_runs[0], b1 = leg1.reg_runs[1];
        const int b2 = leg2.reg_runs[0], a2 = leg2.reg_runs[1];
        s.reg_runs_a += a1 + a2;
        s.reg_runs_b += b1 + b2;

        // Paired per-match regulation run delta for A minus B.
        const double pair_diff = 0.5 * ((double)(a1 - b1) + (double)(a2 - b2));
        record_pair_diff(&s, pair_diff);

        if (leg1.winner == 0) {
            s.wins_a++;
        } else if (leg1.winner == 1) {
            s.wins_b++;
        } else {
            s.ties++;
        }

        if (leg2.winner == 1) {
            s.wins_a++;
        } else if (leg2.winner == 0) {
            s.wins_b++;
        } else {
            s.ties++;
        }
    }

    free(results);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    const double elapsed_s = (double)(t1.tv_sec - t0.tv_sec) + 1e-9 * (double)(t1.tv_nsec - t0.tv_nsec);
    const double matches = (double)(s.pairs_done * 2);
    const double sd = (s.pairs_done > 1) ? sqrt(s.diff_m2 / (double)(s.pairs_done - 1)) : 0.0;
    const double se = (s.pairs_done > 0) ? sd / sqrt((double)s.pairs_done) : 0.0;
    const double ci95 = 1.96 * se;
    const long decided = s.wins_a + s.wins_b;

    printf(
        "\nPNB Arena — %ld swapped-seed pairs (%ld matches, %d-inning periods, seed %u, %.1fs)\n", s.pairs_done,
        s.pairs_done * 2, cfg.innings_per_period, cfg.seed, elapsed_s
    );
    printf(
        "  %s: thought=%d sight=%.2f mem=%.2f tac=%d delay=%d bot=%d  vs  %s: thought=%d sight=%.2f mem=%.2f tac=%d "
        "delay=%d "
        "bot=%d\n\n",
        cfg.name_a, cfg.side_a.thought_ticks, (double)cfg.side_a.sight_error, (double)cfg.side_a.memory_decay,
        cfg.side_a.use_tactics, cfg.side_a.throw_delay_ticks, (int)cfg.side_a.robot, cfg.name_b,
        cfg.side_b.thought_ticks, (double)cfg.side_b.sight_error, (double)cfg.side_b.memory_decay,
        cfg.side_b.use_tactics, cfg.side_b.throw_delay_ticks, (int)cfg.side_b.robot
    );
    printf("  %-34s %+6.2f ± %-5.2f  (95%% CI ±%.2f)\n", "Paired reg run delta (A - B)", s.diff_mean, se, ci95);
    printf(
        "  %-34s %6.2f vs %-5.2f  (combined %.2f / match)\n", "Regulation runs / match",
        (matches > 0.0) ? (double)s.reg_runs_a / matches : 0.0, (matches > 0.0) ? (double)s.reg_runs_b / matches : 0.0,
        (matches > 0.0) ? (double)(s.reg_runs_a + s.reg_runs_b) / matches : 0.0
    );
    if (!cfg.regulation_only) {
        printf(
            "  %-34s %ld - %ld - %ld  (%.1f%% %s win rate)\n", "Match record (A - B - T)", s.wins_a, s.wins_b, s.ties,
            (decided > 0) ? (100.0 * (double)s.wins_a / (double)decided) : 0.0, cfg.name_a
        );
    }
    printf(
        "  %-34s %6.0f avg, %ld max (cap %ld)\n", "Ticks / match",
        (matches > 0.0) ? (double)s.total_ticks / matches : 0.0, s.max_ticks_seen, cfg.max_ticks
    );
    if (s.failed_legs > 0 || s.capped_legs > 0) {
        printf("  FAILED: %ld failed legs, %ld capped legs\n", s.failed_legs, s.capped_legs);
        return 1;
    }
    return 0;
}
