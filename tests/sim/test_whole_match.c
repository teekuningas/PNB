#include "test_helpers.h"
#include "sim_harness.h"
#include "sim_observers.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_batting_order.h"
#include "game_screen.h"
#include "referee.h"
#include "game_record.h"
#include <stdio.h>

// Whole-match simulation proof: play full AI-vs-AI matches across every period boundary —
// Period 0 -> Period 1 -> optional Super Inning -> optional Home-Run Contest (and extra rounds)
// -> MENU_ENTRY_GAME_OVER — verifying that:
//   1. No match stalls or trips a state-validator or progress invariant across any transition.
//   2. Joker resources, batting orders, and contest pair counters reset cleanly at every boundary.
//   3. The sweep exercises 2-period finishes, Super Inning, and Home-Run Contest paths.
//   4. GameConclusion matches Scoreboard and pesäpallo's match-winner rules.
//   5. Every number the HUD strip shows makes sense on every game frame (hud_figures, below).
//   6. Every verdict the referee's whistle signals comes on exactly the tick its witness moves.

#define PERIOD_FRAME_BUDGET 120000L
#define MAX_PERIOD_STEPS 16

static int expected_match_winner(const GameConclusion* c)
{
    int t0p0 = c->period0_runs[0], t1p0 = c->period0_runs[1];
    int t0p1 = c->period1_runs[0], t1p1 = c->period1_runs[1];

    if (t0p0 >= t1p0 && t0p1 >= t1p1 && (t0p0 != t1p0 || t0p1 != t1p1)) return 0;
    if (t0p0 <= t1p0 && t0p1 <= t1p1 && (t0p0 != t1p0 || t0p1 != t1p1)) return 1;

    if (c->period2_runs[0] > c->period2_runs[1]) return 0;
    if (c->period2_runs[1] > c->period2_runs[0]) return 1;

    if (c->period3_runs[0] > c->period3_runs[1]) return 0;
    if (c->period3_runs[1] > c->period3_runs[0]) return 1;

    return -1;
}

// What the HUD shows is what the player reads, so every game frame of every whole match is read through
// the same hud_figures the strip draws, and every number on it must make sense: a batter's number is a
// batting-order place or the contest pair being called, never "0."; the inning lies inside its period
// before any clamp; the contest's batter and pair counter name the same pair.
typedef struct {
    long frames;
    long batter_frames;
    long contest_batter_frames;
    char failure[192];
} HudObserver;

static void hud_fail(HudObserver* o, long frame, const char* what)
{
    if (o->failure[0] == '\0') snprintf(o->failure, sizeof(o->failure), "frame %ld: %s", frame, what);
}

static void hud_observer_hook(const SimGame* g, void* ctx)
{
    HudObserver* o = ctx;
    if (o->failure[0] != '\0' || g->state->screen != SCREEN_GAME) return;

    const SceneView scene = {
        .match = g->state->match,
        .rules = g->state->rules,
        .field = g->state->field_positions,
        .teams = g->state->match_rosters,
        .input = g->state->client_input,
        .players = NULL,
        .paused = 0,
    };
    const HudFigures f = hud_figures(&scene);
    const Scoreboard* sb = &g->state->rules->scoreboard;
    o->frames++;

    if (f.balls < 0 || f.strikes < 0 || f.strikes > 3) hud_fail(o, g->frame, "balls or strikes out of range");
    if (f.runs[0] < 0 || f.runs[1] < 0) hud_fail(o, g->frame, "negative runs");

    if (f.phase.kind == MATCH_PHASE_HOMERUN_CONTEST) {
        if (f.outs != -1) hud_fail(o, g->frame, "the contest shows outs");
        if (f.pair_number < 1 || f.pair_number > f.pair_count) hud_fail(o, g->frame, "pair number outside 1..count");
        if (f.batter_index >= 0) {
            o->contest_batter_frames++;
            if (f.batter_number != f.pair_number) hud_fail(o, g->frame, "contest batter's number is not the pair's");
        }
        return;
    }

    if (f.outs < 0 || f.outs > 3) hud_fail(o, g->frame, "outs outside 0..3");
    const int innings_in_period = (sb->half_innings_in_period + 1) / 2;
    if (f.phase.kind != MATCH_PHASE_SUPER_INNING) {
        const int period_index = (f.phase.kind == MATCH_PHASE_SECOND_PERIOD) ? 1 : 0;
        const int raw_inning = (sb->inning - period_index * sb->half_innings_in_period) / 2 + 1;
        if (raw_inning < 1 || raw_inning > innings_in_period) hud_fail(o, g->frame, "inning outside its period");
    }
    if (f.batter_index >= 0) {
        o->batter_frames++;
        if (!f.batter_is_joker && (f.batter_number < 1 || f.batter_number > PLAYERS_IN_TEAM)) {
            hud_fail(o, g->frame, "a regular batter shown without a batting-order number");
        }
    }
}

// What the referee's whistle signals is what the player hears, so every tick of every whole match holds each verdict
// against a witness of its own in the worlds: a burn is the outs rising, a koppi the catch's evaluation finishing, the
// side change the end-of-inning handshake beginning, an entrance's end the walk onto the field ending (the match's
// first, its beginning; every later one, play resuming), an ehtiminen a runner's safety moving in live play to the
// field base he stands on. Each verdict comes on exactly the tick its witness moves, and never otherwise; and what the
// screen announces is a verdict too.
enum { SIGNALLED_KINDS = 8 }; // koppi, laiton, palo, side change, match's end and beginning, play resuming, ehtiminen

typedef struct {
    int prev_outs;
    int prev_catch_finished;
    EndOfInningTransitionState prev_end_of_inning;
    FoulPlayState prev_foul;
    HomeRunPairState prev_next_pair;
    ReturnKind prev_return;
    int entrances; // walk-outs seen ending in this match
    BaseID prev_safety[ROSTER_SIZE];
    int arrivals_without_safety; // ehtiminen after the runner lost his last base's safety on the way
    int seen[SIGNALLED_KINDS];
    char failure[192];
} VerdictObserver;

static void verdict_fail(VerdictObserver* o, long frame, const char* what)
{
    if (o->failure[0] == '\0') snprintf(o->failure, sizeof(o->failure), "frame %ld: %s", frame, what);
}

static void verdict_observer_hook(const SimGame* g, void* ctx)
{
    VerdictObserver* o = ctx;
    const GameRulesState* r = g->state->rules;
    const MatchSession* m = g->state->match;
    const RefereeVerdicts v = g->state->tick_facts.verdicts;
    const GameEventType said = g->state->announcement;

    const int outs_rose = r->half_inning.outs > o->prev_outs;
    const int catch_finished = r->referee.wounding_evaluation_finished && !o->prev_catch_finished;
    const int inning_ending =
        r->referee.end_of_inning_state == END_INNING_STATE_DETECTED && o->prev_end_of_inning == END_INNING_STATE_NONE;
    const int foul_detected = r->referee.foul_state == FOUL_STATE_DETECTED && o->prev_foul == FOUL_STATE_NONE;
    const int pair_ending =
        r->referee.next_pair_state == HR_PAIR_STATE_DETECTED && o->prev_next_pair == HR_PAIR_STATE_NONE;
    const int entrance_ended = o->prev_return == RETURN_ENTRANCE && m->return_play.kind != RETURN_ENTRANCE;
    const int match_ending =
        inning_ending && referee_predict_period_transition(&r->scoreboard, NULL) == PERIOD_TRANSITION_GAME_OVER;
    int arrived_safely = 0, arrived_without_safety = 0;
    // Live play is judged as the referee judged it: by the ball as the tick began, before ENFORCE could start a return.
    const int live = o->prev_return == RETURN_NONE && !g->state->tick_facts.world_reset;
    for (int slot = 0; slot < ROSTER_SIZE && live; slot++) {
        const BaseID now = r->referee.batting_players[slot].current_safety_base;
        const BattingPresence* body = &m->players[team_player_id(m->batting_team, slot)].batting.presence;
        if ((now == BASE_FIRST || now == BASE_SECOND || now == BASE_THIRD) && now != o->prev_safety[slot] &&
            body->base_id == now && body->state == PLAYER_STATE_ON_BASE) {
            arrived_safely = 1;
            arrived_without_safety |= (o->prev_safety[slot] == BASE_NONE);
        }
    }

    if (g->state->screen == SCREEN_GAME) {
        if (v.burn != outs_rose) verdict_fail(o, g->frame, "a burn without the outs rising, or the reverse");
        if (v.catch_confirmed != catch_finished) verdict_fail(o, g->frame, "a koppi without its catch confirmed");
        if (v.half_inning_over != inning_ending) verdict_fail(o, g->frame, "a side change without its handshake");
        if (v.match_over != match_ending) verdict_fail(o, g->frame, "the match's end whistled on the wrong tick");
        const FieldEntry entered = g->state->tick_facts.field_entered;
        const FieldEntry expected = !entrance_ended     ? FIELD_ENTRY_NONE
                                    : o->entrances == 0 ? FIELD_ENTRY_MATCH_BEGINS
                                                        : FIELD_ENTRY_PLAY_RESUMES;
        if (entered != expected) verdict_fail(o, g->frame, "a walk-out's end heard as the wrong beginning, or unheard");
        if (v.reached_base_safely != arrived_safely) verdict_fail(o, g->frame, "a runner safe on a base, unapplauded");
        if (v.reached_base_safely && !live) verdict_fail(o, g->frame, "an ehtiminen ruled while the ball was dead");
        o->arrivals_without_safety += arrived_without_safety && v.reached_base_safely;
        if (foul_detected && !v.illegal_hit) verdict_fail(o, g->frame, "a foul ruled without its laiton");
        if (v.illegal_hit && !(foul_detected || inning_ending || pair_ending)) {
            verdict_fail(o, g->frame, "a laiton with no foul, side change or pair end behind it");
        }
        if ((said == EVENT_OUT && !v.burn) || (said == EVENT_OUT_OF_BOUNDS && (!v.illegal_hit || v.burn)) ||
            (said == EVENT_WOUNDED && !v.catch_confirmed) ||
            (said == EVENT_INNING_ENDING && (!v.half_inning_over || v.match_over)) ||
            (said == EVENT_MATCH_ENDING && !v.match_over) || (said == EVENT_DECISIVE_RUN && !v.half_inning_over)) {
            verdict_fail(o, g->frame, "the screen announced a verdict the referee did not reach");
        }
        const bool reached[SIGNALLED_KINDS] = {
            v.catch_confirmed,
            v.illegal_hit,
            v.burn,
            v.half_inning_over,
            v.match_over,
            entered == FIELD_ENTRY_MATCH_BEGINS,
            entered == FIELD_ENTRY_PLAY_RESUMES,
            v.reached_base_safely,
        };
        for (int i = 0; i < SIGNALLED_KINDS; i++)
            o->seen[i] += reached[i];
    }
    o->entrances += entrance_ended;

    o->prev_outs = r->half_inning.outs;
    o->prev_catch_finished = r->referee.wounding_evaluation_finished;
    o->prev_end_of_inning = r->referee.end_of_inning_state;
    o->prev_foul = r->referee.foul_state;
    o->prev_next_pair = r->referee.next_pair_state;
    o->prev_return = m->return_play.kind;
    for (int slot = 0; slot < ROSTER_SIZE; slot++)
        o->prev_safety[slot] = r->referee.batting_players[slot].current_safety_base;
}

// The witnesses start where the match stands whenever it is entered between ticks: when the observer is attached, and
// again after the menus bring the teams onto the field for a new period. Then the first tick is judged fairly.
static void verdict_observer_resync(VerdictObserver* o, const SimGame* g)
{
    const GameRulesState* r = g->state->rules;
    o->prev_outs = r->half_inning.outs;
    o->prev_catch_finished = r->referee.wounding_evaluation_finished;
    o->prev_end_of_inning = r->referee.end_of_inning_state;
    o->prev_foul = r->referee.foul_state;
    o->prev_next_pair = r->referee.next_pair_state;
    o->prev_return = g->state->match->return_play.kind;
    for (int slot = 0; slot < ROSTER_SIZE; slot++)
        o->prev_safety[slot] = r->referee.batting_players[slot].current_safety_base;
}

static void verdict_observer_init(VerdictObserver* o, const SimGame* g)
{
    *o = (VerdictObserver){0};
    verdict_observer_resync(o, g);
}

// The game's record, held to the Scoreboard on every frame. Every run the Scoreboard holds is in the record's phases
// and nothing more; every non-contest run is one T in a player's line; the phases' periods only rise; and while play
// is live, the catching side's nine posts are held by the regulars of the line-up the record says, place by place.
typedef struct {
    char failure[160];
    long lineup_frames;
} RecordObserver;

static int record_scoreboard_runs(const Scoreboard* sb, int side)
{
    const TeamInfo* t = &sb->teams[side];
    return t->runs + t->period0_runs + t->period1_runs + t->period2_runs + t->period3_runs;
}

static void record_observer_hook(const SimGame* g, void* ctx)
{
    RecordObserver* o = (RecordObserver*)ctx;
    if (o->failure[0] != '\0') return;
    const GameRecord* record = &g->state->rules->record;
    const Scoreboard* sb = &g->state->rules->scoreboard;
    for (int side = 0; side < 2; side++) {
        int all = 0;
        int regular = 0;
        int tuodut = 0;
        for (int i = 0; i < record->phase_count; i++) {
            const int runs = game_record_phase_runs(&record->phases[i], side);
            all += runs;
            if (record->phases[i].period < 4) regular += runs;
            if (i > 0 && record->phases[i].period <= record->phases[i - 1].period) {
                snprintf(o->failure, sizeof(o->failure), "frame %ld: phase %d does not follow its period", g->frame, i);
                return;
            }
        }
        for (int slot = 0; slot < ROSTER_SIZE; slot++)
            tuodut += record->lines[side][slot].tuodut;
        if (all != record_scoreboard_runs(sb, side) || tuodut != regular) {
            snprintf(
                o->failure, sizeof(o->failure), "frame %ld side %d: record %d runs (%d regular, T %d), scoreboard %d",
                g->frame, side, all, regular, tuodut, record_scoreboard_runs(sb, side)
            );
            return;
        }
    }
    if (record->phase_count <= 0) return;
    const RecordPhase* phase = &record->phases[record->phase_count - 1];
    const MatchSession* match = g->state->match;
    // Live play only: no walk under way, and both worlds agree who bats (a period's last tick has the Scoreboard
    // moved on while the bodies wait for the menus).
    if (phase->period != sb->period || phase->period >= 4 || match->return_play.kind != RETURN_NONE ||
        match->batting_team != get_batting_team_index(sb)) {
        return;
    }
    const int catching = 1 - match->batting_team;
    for (int place = 0; place < PLAYERS_IN_TEAM; place++) {
        const int id = team_player_id(catching, phase->batting_order[catching][place]);
        if (match->players[id].fielding.post != place) {
            snprintf(
                o->failure, sizeof(o->failure), "frame %ld: place %d of the record's line-up does not hold post %d",
                g->frame, place, place
            );
            return;
        }
    }
    o->lineup_frames++;
}

// The record handed out with the conclusion: each phase's runs are the Scoreboard's total for its period.
static int record_matches_conclusion(const GameConclusion* c)
{
    int contest[2] = {0, 0};
    for (int i = 0; i < c->record.phase_count; i++) {
        const RecordPhase* phase = &c->record.phases[i];
        for (int side = 0; side < 2; side++) {
            const int runs = game_record_phase_runs(phase, side);
            if (phase->period >= 4) {
                contest[side] += runs;
            } else if (runs != (phase->period == 0   ? c->period0_runs[side]
                                : phase->period == 1 ? c->period1_runs[side]
                                                     : c->period2_runs[side])) {
                return 0;
            }
        }
    }
    return contest[0] == c->period3_runs[0] && contest[1] == c->period3_runs[1];
}

typedef struct {
    int reached_inter_period;
    int reached_super_inning;
    int reached_homerun_contest;
    int contest_rounds;
    long total_frames;
    long hud_frames;
    long hud_batter_frames;
    long hud_contest_batter_frames;
    int verdicts_seen[SIGNALLED_KINDS];
    int arrivals_without_safety;
    long record_lineup_frames;
} WholeMatchStats;

static int play_whole_match(unsigned int seed, int half_innings_in_period, WholeMatchStats* stats)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    setup.half_innings_in_period = half_innings_in_period;

    SimGame* g = sim_create(&setup, seed);
    if (!g) return 0;

    InvariantObserver inv;
    invariant_observer_init(&inv, 3000L);
    sim_attach(g, invariant_observer_hook, &inv);
    HudObserver hud = {0};
    sim_attach(g, hud_observer_hook, &hud);
    VerdictObserver verdicts;
    verdict_observer_init(&verdicts, g);
    sim_attach(g, verdict_observer_hook, &verdicts);
    RecordObserver record = {0};
    sim_attach(g, record_observer_hook, &record);

    *stats = (WholeMatchStats){0};

    int steps = 0;
    while (steps < MAX_PERIOD_STEPS) {
        steps++;
        long ran = sim_run_until(g, sim_pred_left_game_screen, PERIOD_FRAME_BUDGET);
        if (ran < 0 || g->failed || g->state->screen != SCREEN_MAIN_MENU) {
            printf("    [FAIL] seed=0x%08x step=%d failed=%d reason=%s\n", seed, steps, g->failed, g->fail_reason);
            sim_destroy(g);
            return 0;
        }

        if (g->menu.mode == MENU_ENTRY_GAME_OVER) {
            break;
        }

        if (g->menu.mode == MENU_ENTRY_INTER_PERIOD) {
            stats->reached_inter_period = 1;
        } else if (g->menu.mode == MENU_ENTRY_SUPER_INNING) {
            stats->reached_super_inning = 1;
        } else if (g->menu.mode == MENU_ENTRY_HOMERUN_CONTEST) {
            stats->reached_homerun_contest = 1;
            stats->contest_rounds++;
        } else {
            printf("    [FAIL] seed=0x%08x unexpected menu mode %d\n", seed, (int)g->menu.mode);
            sim_destroy(g);
            return 0;
        }

        if (!sim_advance_period(g)) {
            printf("    [FAIL] seed=0x%08x sim_advance_period failed\n", seed);
            sim_destroy(g);
            return 0;
        }
        verdict_observer_resync(&verdicts, g);

        // Verify post-transition reset invariants across the period boundary.
        const GameRulesState* r = g->state->rules;
        if (r->half_inning.jokers_left != JOKER_COUNT) {
            printf("    [FAIL] seed=0x%08x jokers_left=%d after period resume\n", seed, r->half_inning.jokers_left);
            sim_destroy(g);
            return 0;
        }
        if (r->scoreboard.period < 4) {
            int jokers[JOKER_COUNT];
            batting_team_jokers(&r->scoreboard, jokers);
            const int bat_base = team_player_begin(g->state->match->batting_team);
            for (int j = 0; j < JOKER_COUNT; j++) {
                if (g->state->match->players[bat_base + jokers[j]].batting.joker != JOKER_AVAILABLE) {
                    printf(
                        "    [FAIL] seed=0x%08x joker %d not JOKER_AVAILABLE after period resume\n", seed, jokers[j]
                    );
                    sim_destroy(g);
                    return 0;
                }
            }
            if (r->scoreboard.teams[0].batter_order_index != 0 || r->scoreboard.teams[1].batter_order_index != 0) {
                printf("    [FAIL] seed=0x%08x batter_order_index not reset after period resume\n", seed);
                sim_destroy(g);
                return 0;
            }
        } else {
            int expected_pairs = (r->scoreboard.period == 4) ? 5 : 3;
            if (r->homerun_contest.pair_index != 0 || r->scoreboard.pair_count != expected_pairs) {
                printf(
                    "    [FAIL] seed=0x%08x contest setup mismatch pair_index=%d pair_count=%d (expected %d)\n", seed,
                    r->homerun_contest.pair_index, r->scoreboard.pair_count, expected_pairs
                );
                sim_destroy(g);
                return 0;
            }
        }
    }

    int ok = 1;
    if (g->menu.mode != MENU_ENTRY_GAME_OVER) {
        printf("    [FAIL] seed=0x%08x did not reach GAME_OVER within %d periods\n", seed, MAX_PERIOD_STEPS);
        ok = 0;
    } else {
        const GameConclusion* c = g->state->game_conclusion;
        const Scoreboard* sb = &g->state->rules->scoreboard;
        if (c->period0_runs[0] != sb->teams[0].period0_runs || c->period0_runs[1] != sb->teams[1].period0_runs ||
            c->period1_runs[0] != sb->teams[0].period1_runs || c->period1_runs[1] != sb->teams[1].period1_runs ||
            c->period2_runs[0] != sb->teams[0].period2_runs || c->period2_runs[1] != sb->teams[1].period2_runs ||
            c->period3_runs[0] != sb->teams[0].period3_runs || c->period3_runs[1] != sb->teams[1].period3_runs) {
            printf("    [FAIL] seed=0x%08x GameConclusion disagrees with Scoreboard\n", seed);
            ok = 0;
        }
        if (!record_matches_conclusion(c)) {
            printf("    [FAIL] seed=0x%08x the conclusion's record disagrees with its period totals\n", seed);
            ok = 0;
        }
        int expected_winner = expected_match_winner(c);
        if (expected_winner != c->winner) {
            printf(
                "    [FAIL] seed=0x%08x winner=%d expected=%d (P1 %d-%d, P2 %d-%d, S %d-%d, HR %d-%d)\n", seed,
                c->winner, expected_winner, c->period0_runs[0], c->period0_runs[1], c->period1_runs[0],
                c->period1_runs[1], c->period2_runs[0], c->period2_runs[1], c->period3_runs[0], c->period3_runs[1]
            );
            ok = 0;
        }
    }

    if (hud.failure[0] != '\0') {
        printf("    [FAIL] seed=0x%08x HUD %s\n", seed, hud.failure);
        ok = 0;
    }
    if (record.failure[0] != '\0') {
        printf("    [FAIL] seed=0x%08x record %s\n", seed, record.failure);
        ok = 0;
    }
    stats->record_lineup_frames = record.lineup_frames;
    if (verdicts.failure[0] != '\0') {
        printf("    [FAIL] seed=0x%08x whistle %s\n", seed, verdicts.failure);
        ok = 0;
    }
    if (verdicts.seen[4] != 1 || verdicts.seen[5] != 1) {
        printf(
            "    [FAIL] seed=0x%08x the match began %d times and ended %d times\n", seed, verdicts.seen[5],
            verdicts.seen[4]
        );
        ok = 0;
    }
    for (int i = 0; i < SIGNALLED_KINDS; i++)
        stats->verdicts_seen[i] = verdicts.seen[i];
    stats->arrivals_without_safety = verdicts.arrivals_without_safety;
    stats->total_frames = g->frame;
    stats->hud_frames = hud.frames;
    stats->hud_batter_frames = hud.batter_frames;
    stats->hud_contest_batter_frames = hud.contest_batter_frames;
    sim_destroy(g);
    return ok;
}

int test_whole_match_crosses_all_period_boundaries(void)
{
    int two_period_finishes = 0;
    int super_inning_matches = 0;
    int contest_matches = 0;
    long total_frames = 0;
    long hud_frames = 0;
    long hud_batter_frames = 0;
    long hud_contest_batter_frames = 0;
    int verdicts_seen[SIGNALLED_KINDS] = {0};
    int arrivals_without_safety = 0;
    long record_lineup_frames = 0;

    // 16 short-period matches (2 half-innings/period = 1 full inning per period): fast enough to
    // sweep broadly and reliably hit 2-period finishes, Super Inning, and Home-Run Contest.
    for (unsigned int s = 0; s < 16; s++) {
        WholeMatchStats st;
        ASSERT(play_whole_match(0x20260000u + s, 2, &st), "every short-period whole match must complete cleanly");
        ASSERT_EQ(1, st.reached_inter_period, "every whole match crosses at least Period 0 -> Period 1");
        if (!st.reached_super_inning) two_period_finishes++;
        if (st.reached_super_inning) super_inning_matches++;
        if (st.reached_homerun_contest) contest_matches++;
        total_frames += st.total_frames;
        hud_frames += st.hud_frames;
        hud_batter_frames += st.hud_batter_frames;
        hud_contest_batter_frames += st.hud_contest_batter_frames;
        for (int i = 0; i < SIGNALLED_KINDS; i++)
            verdicts_seen[i] += st.verdicts_seen[i];
        arrivals_without_safety += st.arrivals_without_safety;
        record_lineup_frames += st.record_lineup_frames;
    }

    // Also play 2 full-length matches (4 half-innings/period = standard 2 innings/period).
    for (unsigned int s = 0; s < 2; s++) {
        WholeMatchStats st;
        ASSERT(play_whole_match(0x40400000u + s, 4, &st), "standard 4-half-inning whole match must complete cleanly");
        ASSERT_EQ(1, st.reached_inter_period, "standard match crosses Period 0 -> Period 1");
        if (!st.reached_super_inning) two_period_finishes++;
        if (st.reached_super_inning) super_inning_matches++;
        if (st.reached_homerun_contest) contest_matches++;
        total_frames += st.total_frames;
        hud_frames += st.hud_frames;
        hud_batter_frames += st.hud_batter_frames;
        hud_contest_batter_frames += st.hud_contest_batter_frames;
        for (int i = 0; i < SIGNALLED_KINDS; i++)
            verdicts_seen[i] += st.verdicts_seen[i];
        arrivals_without_safety += st.arrivals_without_safety;
        record_lineup_frames += st.record_lineup_frames;
    }

    printf(
        "    whole matches=18 (2-period=%d super=%d contest=%d) total_frames=%ld\n", two_period_finishes,
        super_inning_matches, contest_matches, total_frames
    );

    ASSERT(two_period_finishes > 0, "whole-match sweep must exercise direct 2-period finishes");
    ASSERT(super_inning_matches > 0, "whole-match sweep must exercise Period 1 -> Super Inning");
    ASSERT(contest_matches > 0, "whole-match sweep must exercise Super Inning -> Home-Run Contest");
    printf(
        "    HUD read on %ld game frames (%ld with a batter, %ld with a contest batter)\n", hud_frames,
        hud_batter_frames, hud_contest_batter_frames
    );
    printf("    the record's line-up held against the fielding posts on %ld frames\n", record_lineup_frames);
    ASSERT(record_lineup_frames > 0, "the record's line-up check must see live play");
    ASSERT(hud_batter_frames > 0, "the HUD check must see batters");
    ASSERT(hud_contest_batter_frames > 0, "the HUD check must see contest batters, where a stored number once lied");
    printf(
        "    signalled: koppi=%d laiton=%d palo=%d vuoronvaihto=%d peli paattyy=%d peli alkaa=%d peli jatkuu=%d "
        "ehtiminen=%d (%d after losing safety on the way)\n",
        verdicts_seen[0], verdicts_seen[1], verdicts_seen[2], verdicts_seen[3], verdicts_seen[4], verdicts_seen[5],
        verdicts_seen[6], verdicts_seen[7], arrivals_without_safety
    );
    for (int i = 0; i < SIGNALLED_KINDS; i++)
        ASSERT(verdicts_seen[i] > 0, "the sweep must see every verdict the referee signals");
    ASSERT(arrivals_without_safety > 0, "the sweep must see a runner reach a base after losing safety on the way");
    return TEST_PASSED;
}
