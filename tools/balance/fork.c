/*
    fork.c — what a choice is worth: copy the World, try every choice, play each copy on, compare.

    The arena says who wins and the balance report how much is scored. This says WHY, by asking the game itself:

      values   what the half-inning is still worth from every situation, solved from the play
      races    what the judge foresaw for each runner as a hit was read, against what became of him
      hits     where the ordinary batter hits, how hard, and what comes of it: has he a favourite?
      batter   a batter who tries his hits in copies of the World, against the ordinary fielding
      fielder  a fielding captain who tries his shapes and heights so, against the ordinary batting
      map      the worth of every hit on a grid against each shape: where the field is open
      pitch    four pitches against runners who stay or leave with the ball, solved as a table: is there a choice to
   mix?

    A copy is played on to the next pitch and the situation it leaves is worth what `values` found, so a trial costs one
    play and not a half-inning. What `batter` and `fielder` win over the ordinary mind is what that mind leaves on the
    field: a lower bound, because they look one pitch ahead and at the choices they are given.

    Two honest limits. The one who tries sees the pitch under way, a wrong one included. And everything is measured
    against our own AI, so an answer may be a truth about the game or a fault in the other side.

    Compiled by `make check` beside balance_report so it never drifts from the engine. Run it from the repository.
*/

#include "actions/batting_system.h"
#include "actions/pitching_system.h"
#include "actions_pure/pitching_physics.h"
#include "ai/ai_memory.h"
#include "ai/play_judge.h"
#include "base_control.h"
#include "base_logic.h"
#include "field.h"
#include "rng.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_strikes.h"
#include "sim_harness.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define SITUATIONS 72 // men on the bases (8) x outs (3) x strikes (3)
#define HALF_INNING_OVER SITUATIONS
#define HALF_INNINGS_PER_MATCH 16
#define PLAY_TICK_LIMIT 20000L
#define MAX_WORKERS 64

typedef enum { MODE_VALUES, MODE_RACES, MODE_HITS, MODE_BATTER, MODE_FIELDER, MODE_MAP, MODE_PITCH } Mode;

static const char* const MODE_NAMES[] = {"values", "races", "hits", "batter", "fielder", "map", "pitch"};
static const char* const BASES[] = {"nobody", "1st", "2nd", "1st 2nd", "3rd", "1st 3rd", "2nd 3rd", "all"};
static const char* const SHAPES[] = {"automatic", "left", "right", "short", "deep"};
static const char* const HEIGHTS[] = {"low", "half-high", "tolppa"};
static const float HEIGHT_POWER[] = {0.10f, 0.42f, 0.90f};

static const char* const PITCHES[] = {
    "low", "half-high", "tolppa", "low, wrong"
}; // the heights, and one beside the plate

#define PITCH_COUNT 4
#define WRONG_PITCH 3
#define WRONG_BY 1.6f // half-widths of the plate
#define SHAPE_COUNT 5
#define HEIGHT_COUNT 3
#define PLAN_COUNT (SHAPE_COUNT * HEIGHT_COUNT)

typedef struct {
    Mode mode;
    int workers;
    int games; // half-matches of 8 half-innings, for each worker
    int value_games; // the same, for solving the values first
    unsigned int seed;
    int hits; // hits the trying batter draws
    int repeats; // plays of each choice in the first round
    int bases; // the situation `map` looks at
    AIMindDials dials;
} ForkConfig;

typedef enum {
    RECORD_HALF_INNING, // x = runs
    RECORD_STEP, // a = situation, b = the next one, x = runs between
    RECORD_HIT, // a = situation, b = direction, c = HIT_* + 3 x how hard, x = metres to where it is taken, y = runs
    RECORD_CHOICE, // a = situation, b = the plan chosen (fielder), x = ordinary worth, y = worth of the best
    RECORD_PITCH, // a = situation, b = the pitch, c = they leave with it, x = worth
    RECORD_CELL, // a = shape, b = grid cell, c = leaves with the pitch, x = worth gained
    RECORD_RUNNER, // a = foreseen (RACE_*), b = what became of him (FATE_*)
} RecordKind;

typedef struct {
    RecordKind kind;
    int a, b, c;
    float x, y;
} Record;

static double values[SITUATIONS + 1]; // the half-inning over is worth nothing more
static unsigned int own_seed; // this tool's own stream: nobody in the game draws from it

// ---- Moments ----------------------------------------------------------------------------------------------------

static int situation_of(const SimGame* g)
{
    const MatchSession* match = g->state->match;
    const GameRulesState* rules = g->state->rules;
    int men = 0;
    for (int base = BASE_FIRST; base <= BASE_THIRD; base++) {
        if (get_base_controller(match, &rules->referee, (BaseID)base) != -1) men |= 1 << (base - 1);
    }
    const int outs = (rules->half_inning.outs > 2) ? 2 : rules->half_inning.outs;
    const int strikes = (rules->half_inning.strikes > 2) ? 2 : rules->half_inning.strikes;
    return men * 9 + outs * 3 + strikes;
}

static AIMind* batting_mind(const SimGame* g)
{
    return &g->state->ai_controller->minds[g->state->match->batting_team];
}

static AIMind* fielding_mind(const SimGame* g)
{
    return &g->state->ai_controller->minds[1 - g->state->match->batting_team];
}

// The first tick of the pause before a pitch: the play before it is settled and nothing of the next is decided.
static bool at_rest(const SimGame* g)
{
    return !pitch_is_being_delivered(g->state->match) && fielding_mind(g)->batter_ready_timer == 1;
}

// The first tick a swing may be chosen for the pitch under way.
static bool swing_is_open(const SimGame* g)
{
    const MatchSession* match = g->state->match;
    return match->catching_action.kind == CATCHING_ACTION_PITCHING && !batting_mind(g)->swing.decided &&
           swing_may_be_declared(match);
}

typedef struct {
    SimWorldCapture world;
    int inning, period, runs;
} Moment;

static bool half_inning_is_over(const SimGame* g, int inning, int period)
{
    const Scoreboard* board = &g->state->rules->scoreboard;
    return g->state->screen != SCREEN_GAME || board->inning != inning || board->period != period ||
           g->state->match->return_play.kind == RETURN_SIDE_CHANGE;
}

static void take_moment(Moment* moment, const SimGame* g)
{
    sim_capture_world(&moment->world, g);
    moment->inning = g->state->rules->scoreboard.inning;
    moment->period = g->state->rules->scoreboard.period;
    moment->runs = g->state->rules->half_inning.runs_in_inning;
}

static void return_to(const Moment* moment, SimGame* g)
{
    sim_restore_world(&moment->world, g);
    g->state->screen = SCREEN_GAME;
    g->failed = 0;
}

// Another future from the same moment: every stream starts anew, so no trial knows what will really happen.
static void another_future(const Moment* moment, SimGame* g)
{
    return_to(moment, g);
    for (int team = 0; team < 2; team++) {
        g->state->ai_controller->minds[team].rng_seed = rng_split(&own_seed);
    }
    g->state->match->rng_seed = rng_split(&own_seed);
}

// ---- Choices ----------------------------------------------------------------------------------------------------

typedef struct {
    float heading, loft, power;
    int with_the_pitch;
} TriedHit;

// The engine's generator gives 15 bits: ask it for no more than that, or the far end of every range is never drawn.
static float draw(float low, float high)
{
    return low + (high - low) * (float)seeded_rand(&own_seed, 10001) / 10000.0f;
}

// The hand is the game's own (batting_ai.c): up to 2 ticks off in the aim, a triangular 1.8 in the swing.
static void choose_swing(SimGame* g, TriedHit hit)
{
    batting_mind(g)->thought_wait = PLAY_TICK_LIMIT; // or he would think of something better on the way
    batting_mind(g)->swing = (AISwingPlan){
        .decided = 1,
        .power = hit.power,
        .loft = hit.loft,
        .with_the_pitch = hit.with_the_pitch,
        .angle = -(hit.heading + draw(-2.0f, 2.0f) * BATTER_ANGLE_SPEED_CONSTANT),
        .vertical_tick_error = draw(-0.9f, 0.9f) + draw(-0.9f, 0.9f),
    };
}

// A shape is asked for as the captain would come to it, through what he remembers of the hits.
static void choose_shape(SimGame* g, int shape)
{
    AIHitMemory* memory = &fielding_mind(g)->memory;
    float* const habit[SHAPE_COUNT] = {NULL, &memory->left, &memory->right, &memory->short_hit, &memory->deep_hit};
    *memory = (AIHitMemory){0};
    if (habit[shape]) *habit[shape] = 1000.0f;
}

// What is laid down for the next pitch; whatever is not is each side's own choice.
typedef struct {
    int pitch; // PITCHES, -1 = the captain's own
    int leaves; // the runners leave with it: 1, 0, or -1 = the batter's own
    const TriedHit* hit; // NULL = the batter's own
} LaidDown;

static const LaidDown NOTHING_LAID_DOWN = {-1, -1, NULL};

static void give_the_pitch(MatchSession* match, int pitch)
{
    const float power = HEIGHT_POWER[pitch % HEIGHT_COUNT];
    match->catching_action.as.pitch.power = power;
    if (pitch == WRONG_PITCH) {
        match->catching_action.as.pitch.direction = WRONG_BY * pitch_plate_direction_half_width(power);
    }
}

// The height counts from the crouch, the direction from the moment it is aimed.
static bool pitch_may_be_given(const MatchSession* match, int pitch)
{
    return match->catching_action.kind == CATCHING_ACTION_PITCHING &&
           (pitch != WRONG_PITCH || match->catching_action.as.pitch.aimed);
}

// Play on until the next pitch is waited for: the runs, and what the situation left is worth.
static double play_on(SimGame* g, const Moment* from, LaidDown laid)
{
    int runs = from->runs;
    bool pitched = false, given = laid.pitch < 0;
    for (long tick = 0; tick < PLAY_TICK_LIMIT; tick++) {
        if (!pitched && swing_is_open(g)) {
            if (laid.hit) choose_swing(g, *laid.hit);
            if (laid.leaves >= 0) batting_mind(g)->idea.with_the_pitch = laid.leaves;
        }
        sim_tick(g);
        if (half_inning_is_over(g, from->inning, from->period)) return runs - from->runs;
        MatchSession* match = g->state->match;
        if (!given && pitch_may_be_given(match, laid.pitch)) {
            give_the_pitch(match, laid.pitch);
            given = true;
        }
        if (g->state->rules->half_inning.runs_in_inning > runs) runs = g->state->rules->half_inning.runs_in_inning;
        if (match->ball.pitch_in_flight) pitched = true;
        if (pitched && at_rest(g)) return runs - from->runs + values[situation_of(g)];
    }
    fprintf(stderr, "fork: a play did not end in %ld ticks\n", PLAY_TICK_LIMIT);
    return runs - from->runs;
}

#define MOST_CHOICES 256

// Try all, keep the best quarter, try those three times as often, and so on: the plays go where the answer is close.
// `sign` is 1 for the side that wants runs and -1 for the other.
static int best_choice(int count, int repeats, int sign, double (*worth)(int choice, void* ctx), void* ctx)
{
    double sum[MOST_CHOICES] = {0};
    int played[MOST_CHOICES] = {0}, left[MOST_CHOICES];
    for (int i = 0; i < count; i++)
        left[i] = i;
    while (count > 1) {
        for (int i = 0; i < count; i++) {
            for (int n = 0; n < repeats; n++)
                sum[left[i]] += sign * worth(left[i], ctx);
            played[left[i]] += repeats;
        }
        for (int i = 1; i < count; i++) {
            for (int j = i; j > 0 && sum[left[j]] / played[left[j]] > sum[left[j - 1]] / played[left[j - 1]]; j--) {
                const int swap = left[j];
                left[j] = left[j - 1];
                left[j - 1] = swap;
            }
        }
        count = (count <= 3) ? 1 : (count + 3) / 4;
        repeats *= 3;
    }
    return left[0];
}

typedef struct {
    SimGame* game;
    Moment moment;
    TriedHit hits[MOST_CHOICES];
} Trial;

static double worth_of_hit(int choice, void* ctx)
{
    Trial* trial = ctx;
    another_future(&trial->moment, trial->game);
    return play_on(trial->game, &trial->moment, (LaidDown){-1, -1, &trial->hits[choice]});
}

static double worth_of_plan(int choice, void* ctx)
{
    Trial* trial = ctx;
    another_future(&trial->moment, trial->game);
    if (choice < 0) return play_on(trial->game, &trial->moment, NOTHING_LAID_DOWN);
    choose_shape(trial->game, choice / HEIGHT_COUNT);
    return play_on(trial->game, &trial->moment, (LaidDown){choice % HEIGHT_COUNT, -1, NULL});
}

// The gain is taken from plays of its own: the plays that made a choice look best flatter it.
static Record judged_choice(Trial* trial, double (*worth)(int, void*), int best, int ordinary, int situation)
{
    enum { PLAYS = 24 };
    double sum_best = 0.0, sum_ordinary = 0.0;
    for (int n = 0; n < PLAYS; n++) {
        sum_best += worth(best, trial);
        sum_ordinary += worth(ordinary, trial);
    }
    return (Record){RECORD_CHOICE, situation, best, 0, (float)(sum_ordinary / PLAYS), (float)(sum_best / PLAYS)};
}

static void write_record(FILE* out, Record record)
{
    fwrite(&record, sizeof(record), 1, out);
}

static void try_the_swing(Trial* trial, const ForkConfig* cfg, FILE* out)
{
    SimGame* g = trial->game;
    take_moment(&trial->moment, g);
    const int situation = situation_of(g);

    sim_tick(g); // the ordinary batter's own choice comes first among them
    const AISwingPlan own = batting_mind(g)->swing;
    int count = 0;
    trial->hits[count++] = (TriedHit){-own.angle, own.loft, own.power, own.with_the_pitch};
    for (int i = 0; i < cfg->hits; i++) {
        TriedHit hit = {draw(-0.55f, 0.55f), draw(-0.20f, 0.75f), draw(0.15f, 1.0f), 0};
        trial->hits[count++] = hit;
        if (situation < 9) continue; // nobody on base to leave with the pitch
        hit.with_the_pitch = 1;
        trial->hits[count++] = hit;
    }
    const int best = best_choice(count, cfg->repeats, 1, worth_of_hit, trial);
    write_record(out, judged_choice(trial, worth_of_hit, best, 0, situation));
    return_to(&trial->moment, g);
    batting_mind(g)->rng_seed = rng_split(&own_seed); // or he would picture the same hits before every pitch
    choose_swing(g, trial->hits[best]);
}

static int try_the_plan(Trial* trial, const ForkConfig* cfg, FILE* out)
{
    take_moment(&trial->moment, trial->game);
    const int best = best_choice(PLAN_COUNT, 2 * cfg->repeats, -1, worth_of_plan, trial);
    write_record(out, judged_choice(trial, worth_of_plan, best, -1, situation_of(trial->game)));
    return_to(&trial->moment, trial->game);
    choose_shape(trial->game, best / HEIGHT_COUNT);
    return best;
}

// ---- The pitch as a table ---------------------------------------------------------------------------------------

static void play_the_table(Trial* trial, const ForkConfig* cfg, FILE* out)
{
    take_moment(&trial->moment, trial->game);
    const int situation = situation_of(trial->game);
    for (int pitch = 0; pitch < PITCH_COUNT; pitch++) {
        for (int leaves = 0; leaves < 2; leaves++) {
            double sum = 0.0;
            for (int n = 0; n < cfg->repeats; n++) {
                another_future(&trial->moment, trial->game);
                sum += play_on(trial->game, &trial->moment, (LaidDown){pitch, leaves, NULL});
            }
            write_record(out, (Record){RECORD_PITCH, situation, pitch, leaves, (float)(sum / cfg->repeats), 0});
        }
    }
    return_to(&trial->moment, trial->game);
}

// ---- The map ----------------------------------------------------------------------------------------------------

#define MAP_HEADINGS 12
#define MAP_POWERS 9
#define MAP_LOFTS 2
#define MAP_CELLS (MAP_LOFTS * MAP_POWERS * MAP_HEADINGS)

static const float MAP_LOFT[MAP_LOFTS] = {0.0f, 0.22f};

static TriedHit map_hit(int cell)
{
    return (TriedHit){
        .heading = -0.55f + 0.1f * (float)(cell % MAP_HEADINGS),
        .loft = MAP_LOFT[cell / (MAP_HEADINGS * MAP_POWERS)],
        .power = 0.12f + 0.11f * (float)(cell / MAP_HEADINGS % MAP_POWERS),
    };
}

static void draw_the_map(Trial* trial, FILE* out)
{
    SimGame* g = trial->game;
    take_moment(&trial->moment, g);
    const int situation = situation_of(g);
    for (int shape = 0; shape < SHAPE_COUNT; shape++) {
        for (int cell = 0; cell < MAP_CELLS; cell++) {
            TriedHit hit = map_hit(cell);
            hit.with_the_pitch = (situation >= 9) ? seeded_rand(&own_seed, 2) : 0;
            another_future(&trial->moment, g);
            choose_shape(g, shape);
            const double gain = play_on(g, &trial->moment, (LaidDown){-1, -1, &hit}) - values[situation];
            write_record(out, (Record){RECORD_CELL, shape, cell, hit.with_the_pitch, (float)gain, 0.0f});
        }
    }
    return_to(&trial->moment, g);
}

// ---- The races --------------------------------------------------------------------------------------------------

typedef enum { RACE_LOST, RACE_CLOSE_LOST, RACE_CLOSE_WON, RACE_WON, RACE_UNDER_KOPPI, RACE_COUNT } Race;
typedef enum { FATE_ADVANCED, FATE_STAYED, FATE_OUT, FATE_WOUNDED, FATE_COUNT } Fate;

static const char* const RACE_NAMES[] = {
    "sent, race lost by 0.4 s+", "sent, lost by less", "sent, won by less than 0.4 s",
    "sent, won by 0.4 s+",       "sent under a koppi",
};
#define CLOSE_RACE_TICKS 20.0f

typedef struct {
    int count;
    int player[ROSTER_SIZE];
    BaseID from[ROSTER_SIZE];
    Race race[ROSTER_SIZE];
} Foreseen;

static void foresee_the_races(const SimGame* g, Foreseen* seen)
{
    const MatchSession* match = g->state->match;
    const GameRulesState* rules = g->state->rules;
    const FieldPositions* field = g->state->field_positions;
    const int left = CORRECT_PITCHES_PER_BATTING_TURN - rules->half_inning.strikes;
    const BattingStake stake = {.tries_left = (left > 0) ? left : 0};
    const BallClock clock = read_ball_clock(match, field);
    const RunningPlan plan = judge_running(match, rules, field, &clock, stake);
    seen->count = 0;
    for (int i = team_player_begin(match->batting_team); i < team_player_end(match->batting_team); i++) {
        if (!plan.goes[i]) continue;
        const BaseID from = match->players[i].batting.presence.base_id;
        const BaseID next = (from == BASE_THIRD) ? BASE_HOME : (BaseID)(from + 1);
        const float spare = clock.to[next].ticks - runner_ticks_forward(match, field, i);
        Race race = (spare > 0.0f) ? RACE_CLOSE_WON : RACE_CLOSE_LOST;
        if (fabsf(spare) >= CLOSE_RACE_TICKS) race = (spare > 0.0f) ? RACE_WON : RACE_LOST;
        if (clock.koppi_ticks > 0.0f) race = RACE_UNDER_KOPPI;
        seen->player[seen->count] = i;
        seen->from[seen->count] = from;
        seen->race[seen->count++] = race;
    }
}

static void tell_the_fates(const SimGame* g, Foreseen* seen, FILE* out)
{
    for (int i = 0; i < seen->count; i++) {
        const int player = seen->player[i];
        const RefereePlayerState* legal = &g->state->rules->referee.batting_players[player_slot(player)];
        const BaseID base = g->state->match->players[player].batting.presence.base_id;
        Fate fate = FATE_STAYED;
        if (legal->has_scored || base > seen->from[i]) fate = FATE_ADVANCED;
        if (legal->status == PLAYER_STATUS_WOUNDED) fate = FATE_WOUNDED;
        if (legal->status == PLAYER_STATUS_OUT) fate = FATE_OUT;
        write_record(out, (Record){RECORD_RUNNER, seen->race[i], fate, 0, 0.0f, 0.0f});
    }
    seen->count = 0;
}

// ---- A worker plays ---------------------------------------------------------------------------------------------

// ---- The hits ---------------------------------------------------------------------------------------------------

#define DIRECTIONS 8 // from the left line to the right, 8 degrees each
#define DIRECTION_RAD (8.0f * (float)M_PI / 180.0f)
#define HARDNESSES 3 // under 16 m/s, under 32, over
enum { HIT_FAIR, HIT_OUTSIDE, HIT_CAUGHT, HIT_ENDS };

typedef struct {
    bool live, taken, grounded;
    int direction, hardness, end;
    float metres;
} WatchedHit;

static void see_the_hit(const SimGame* g, WatchedHit* hit)
{
    const BallInfo* ball = &g->state->match->ball;
    const Vector3D v = ball->velocity;
    const float speed = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z) * 50.0f;
    int direction = (int)floorf(atan2f(v.x, -v.z) / DIRECTION_RAD) + DIRECTIONS / 2;
    if (direction < 0) direction = 0;
    if (direction >= DIRECTIONS) direction = DIRECTIONS - 1;
    *hit = (WatchedHit){.live = true, .direction = direction, .hardness = (speed >= 16.0f) + (speed >= 32.0f)};
}

static void follow_the_hit(const SimGame* g, WatchedHit* hit)
{
    const BallInfo* ball = &g->state->match->ball;
    if (!hit->live) return;
    if (g->state->rules->referee.foul_state != FOUL_STATE_NONE) hit->end = HIT_OUTSIDE;
    if (hit->taken) return;
    hit->metres = hypotf(ball->location.x, ball->location.z - HOME_LINE_Z);
    if (ball->holder == -1) {
        hit->grounded = ball->flight_has_hit_ground; // the catch itself wipes this
        return;
    }
    hit->taken = true;
    if (!hit->grounded && hit->end == HIT_FAIR) hit->end = HIT_CAUGHT;
}

typedef struct {
    int inning; // the half-inning under way, -1 between two
    int situation; // where the last pitch was waited for
    int runs, runs_then;
    int plan; // the fielder's choice for the pitch to come, -1 none
    Foreseen seen;
    WatchedHit hit;
} Watch;

static void write_the_hit(Watch* watch, FILE* out)
{
    const WatchedHit* hit = &watch->hit;
    if (hit->live) {
        const int kind = hit->hardness * HIT_ENDS + hit->end;
        const float runs = (float)(watch->runs - watch->runs_then);
        write_record(out, (Record){RECORD_HIT, watch->situation, hit->direction, kind, hit->metres, runs});
    }
    watch->hit.live = false;
}

// One tick of an ordinary match, with the choices of whoever is trying put in as they fall due.
static void watch_a_tick(Trial* trial, const ForkConfig* cfg, Mode mode, Watch* watch, FILE* out)
{
    SimGame* g = trial->game;
    MatchSession* match = g->state->match;
    if (mode == MODE_BATTER && swing_is_open(g)) try_the_swing(trial, cfg, out);
    const int reading = match->ball.reaction_ticks;
    const bool was_batted = match->ball.batted_in_flight;
    sim_tick(g);
    if (g->failed) return;
    if (mode == MODE_HITS && watch->inning >= 0) {
        if (!was_batted && match->ball.batted_in_flight) see_the_hit(g, &watch->hit);
        follow_the_hit(g, &watch->hit);
    }

    if (watch->inning >= 0 && half_inning_is_over(g, watch->inning, 0)) {
        write_record(
            out, (Record){RECORD_STEP, watch->situation, HALF_INNING_OVER, 0, watch->runs - watch->runs_then, 0}
        );
        write_record(out, (Record){RECORD_HALF_INNING, 0, 0, 0, watch->runs, 0});
        write_the_hit(watch, out);
        watch->inning = -1;
        watch->seen.count = 0;
    }
    if (g->state->screen != SCREEN_GAME || match->return_play.kind == RETURN_SIDE_CHANGE) return;

    const GameRulesState* rules = g->state->rules;
    if (rules->half_inning.runs_in_inning > watch->runs) watch->runs = rules->half_inning.runs_in_inning;
    if (watch->plan >= 0 && match->catching_action.kind == CATCHING_ACTION_PITCHING) {
        match->catching_action.as.pitch.power = HEIGHT_POWER[watch->plan % HEIGHT_COUNT];
        watch->plan = -1;
    }
    if (mode == MODE_RACES && reading > 0 && match->ball.reaction_ticks == 0 &&
        rules->between_pitch.bat_outcome == BAT_OUTCOME_HIT) {
        foresee_the_races(g, &watch->seen);
    }
    if (!at_rest(g)) return;

    const int situation = situation_of(g);
    if (watch->inning < 0) {
        watch->inning = rules->scoreboard.inning;
        watch->runs = rules->half_inning.runs_in_inning;
    } else {
        write_record(out, (Record){RECORD_STEP, watch->situation, situation, 0, watch->runs - watch->runs_then, 0});
    }
    write_the_hit(watch, out);
    watch->situation = situation;
    watch->runs_then = watch->runs;
    if (mode == MODE_RACES) tell_the_fates(g, &watch->seen, out);
    if (mode == MODE_FIELDER) watch->plan = try_the_plan(trial, cfg, out);
    if (mode == MODE_MAP && situation / 9 == cfg->bases) draw_the_map(trial, out);
    if (mode == MODE_PITCH && situation / 9 != 0) play_the_table(trial, cfg, out);
}

static int play_games(const ForkConfig* cfg, Mode mode, int worker, int games, FILE* out)
{
    static Trial trial;
    own_seed = cfg->seed * 104729u + (unsigned int)worker * 7919u;
    for (int n = 0; n < games; n++) {
        const int turn = worker * games + n;
        const int club0 = turn % 12, club1 = (club0 + 1 + (turn * 5) % 11) % 12;
        GameSetup setup;
        sim_make_normal_setup(&setup, club0, club1, CONTROL_AI, CONTROL_AI);
        setup.half_innings_in_period = 8;
        setup.plays_first = turn & 1;
        trial.game = sim_create(&setup, rng_split(&own_seed));
        // Without the clubs' file the harness goes on with unrated men, and every figure is quietly wrong.
        if (!trial.game || trial.game->state->match->players[0].attributes.speed == 0) return 1;
        for (int team = 0; team < 2; team++)
            trial.game->state->ai_controller->minds[team].dials = cfg->dials;

        Watch watch = {.inning = -1, .plan = -1};
        while (trial.game->state->screen == SCREEN_GAME && !trial.game->failed) {
            watch_a_tick(&trial, cfg, mode, &watch, out);
        }
        const int failed = trial.game->failed;
        sim_destroy(trial.game);
        if (failed) return 1;
    }
    return 0;
}

// Everybody plays in a process of his own and leaves his records in a file that vanishes with the last reader.
static Record* play_everywhere(const ForkConfig* cfg, Mode mode, int games, long* count)
{
    FILE* files[MAX_WORKERS];
    pid_t children[MAX_WORKERS];
    fflush(NULL);
    for (int w = 0; w < cfg->workers; w++) {
        files[w] = tmpfile();
        if (!files[w]) return NULL;
        children[w] = fork();
        if (children[w] < 0) return NULL;
        if (children[w] == 0) {
            const int failed = play_games(cfg, mode, w, games, files[w]);
            _exit((fflush(files[w]) != 0 || failed) ? 1 : 0);
        }
    }
    Record* records = NULL;
    bool ok = true;
    *count = 0;
    for (int w = 0; w < cfg->workers; w++) {
        int status = 0;
        waitpid(children[w], &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) ok = false;
        fseek(files[w], 0, SEEK_END);
        const long more = ftell(files[w]) / (long)sizeof(Record);
        rewind(files[w]);
        Record* grown = realloc(records, (size_t)(*count + more + 1) * sizeof(Record));
        if (!grown) exit(1);
        records = grown;
        *count += (long)fread(records + *count, sizeof(Record), (size_t)more, files[w]);
        fclose(files[w]);
    }
    if (!ok) {
        fprintf(stderr, "error: a worker failed. Is this run from the repository, where data/ is?\n");
        exit(1);
    }
    return records;
}

// ---- What came of it --------------------------------------------------------------------------------------------

// Every situation is worth the runs up to the next pitch and what the situation there is worth. Solved by repeating
// that until it stands still. A seldom seen count leans on the same bases with a strike less.
static void solve_values(const Record* records, long count, long seen[SITUATIONS])
{
    enum { ROUNDS = 400, LEAN = 5 };
    memset(values, 0, sizeof(values));
    for (int round = 0; round < ROUNDS; round++) {
        double sum[SITUATIONS] = {0};
        memset(seen, 0, SITUATIONS * sizeof(seen[0]));
        for (long i = 0; i < count; i++) {
            if (records[i].kind != RECORD_STEP) continue;
            sum[records[i].a] += (double)records[i].x + values[records[i].b];
            seen[records[i].a]++;
        }
        for (int s = 0; s < SITUATIONS; s++) {
            const int lean = (s % 3 != 0) ? LEAN : 0;
            const double like = lean ? values[s - 1] : 0.0;
            if (seen[s] + lean > 0) values[s] = (sum[s] + lean * like) / (double)(seen[s] + lean);
        }
    }
}

static void print_runs(const Record* records, long count)
{
    double n = 0.0, sum = 0.0, squares = 0.0;
    for (long i = 0; i < count; i++) {
        if (records[i].kind != RECORD_HALF_INNING) continue;
        n += 1.0;
        sum += (double)records[i].x;
        squares += (double)records[i].x * (double)records[i].x;
    }
    if (n < 2.0) return;
    const double mean = sum / n, sd = sqrt((squares - n * mean * mean) / (n - 1.0));
    printf(
        "  Runs / match %.2f ± %.2f  (95%%, from %.0f half-innings)\n", HALF_INNINGS_PER_MATCH * mean,
        HALF_INNINGS_PER_MATCH * 1.96 * sd / sqrt(n), n
    );
}

static void print_values(const long seen[SITUATIONS])
{
    printf("\n  Runs still to come, by outs, with no strikes (times seen)\n");
    printf("  %-10s %16s %16s %16s\n", "on base", "no outs", "one", "two");
    for (int men = 0; men < 8; men++) {
        printf("  %-10s", BASES[men]);
        for (int outs = 0; outs < 3; outs++) {
            const int s = men * 9 + outs * 3;
            printf("  %6.3f (%5ld)", values[s], seen[s]);
        }
        printf("\n");
    }
}

static void print_choices(const Record* records, long count, Mode mode)
{
    printf("\n  %-10s %7s %10s %8s %16s\n", "on base", "pitches", "ordinary", "best", "difference (se)");
    for (int men = 0; men < 8; men++) {
        double n = 0.0, ordinary = 0.0, best = 0.0, gain = 0.0, squares = 0.0;
        int shapes[SHAPE_COUNT] = {0}, heights[HEIGHT_COUNT] = {0};
        for (long i = 0; i < count; i++) {
            const Record* r = &records[i];
            if (r->kind != RECORD_CHOICE || r->a / 9 != men) continue;
            const double d = (double)r->y - (double)r->x;
            n += 1.0;
            ordinary += (double)r->x;
            best += (double)r->y;
            gain += d;
            squares += d * d;
            if (mode == MODE_FIELDER) {
                shapes[r->b / HEIGHT_COUNT]++;
                heights[r->b % HEIGHT_COUNT]++;
            }
        }
        if (n < 2.0) continue;
        const double se = sqrt((squares - gain * gain / n) / (n - 1.0) / n);
        printf("  %-10s %7.0f %10.3f %8.3f %+8.3f (%.3f)", BASES[men], n, ordinary / n, best / n, gain / n, se);
        if (mode == MODE_FIELDER) {
            for (int s = 0; s < SHAPE_COUNT; s++)
                printf("  %s %.0f%%", SHAPES[s], 100.0 * shapes[s] / n);
            printf("  |");
            for (int h = 0; h < HEIGHT_COUNT; h++)
                printf("  %s %.0f%%", HEIGHTS[h], 100.0 * heights[h] / n);
        }
        printf("\n");
    }
}

static void print_hits(const Record* records, long count)
{
    static const char* const HARD[HARDNESSES] = {"soft", "middling", "hard"};
    printf("\n  Where the hits go, %% of all from that situation, from the left line to the right (8 degrees each)\n");
    printf(
        "  %-10s %6s  %-39s %-17s %-23s %7s %6s\n", "on base", "hits", "direction", "soft/mid/hard",
        "fair/outside/caught", "metres", "runs"
    );
    for (int men = -1; men < 8; men++) {
        double all = 0.0, metres = 0.0, runs = 0.0, where[DIRECTIONS] = {0}, how[HARDNESSES] = {0}, end[HIT_ENDS] = {0};
        for (long i = 0; i < count; i++) {
            const Record* r = &records[i];
            if (r->kind != RECORD_HIT || (men >= 0 && r->a / 9 != men)) continue;
            all += 1.0;
            where[r->b] += 1.0;
            how[r->c / HIT_ENDS] += 1.0;
            end[r->c % HIT_ENDS] += 1.0;
            metres += (double)r->x;
            runs += (double)r->y;
        }
        if (all == 0.0) continue;
        printf("  %-10s %6.0f ", (men < 0) ? "any" : BASES[men], all);
        for (int d = 0; d < DIRECTIONS; d++)
            printf("%5.0f", 100.0 * where[d] / all);
        printf(
            "    %3.0f/%3.0f/%3.0f       %3.0f/%3.0f/%3.0f          %7.1f %6.3f\n", 100.0 * how[0] / all,
            100.0 * how[1] / all, 100.0 * how[2] / all, 100.0 * end[0] / all, 100.0 * end[1] / all,
            100.0 * end[2] / all, metres / all, runs / all
        );
    }
    printf(
        "\n  By how hard and which way: hits, %% fair, metres to where a fair one is taken, runs a fair one brings\n"
    );
    for (int h = 0; h < HARDNESSES; h++) {
        for (int d = 0; d < DIRECTIONS; d++) {
            double all = 0.0, fair = 0.0, metres = 0.0, runs = 0.0;
            for (long i = 0; i < count; i++) {
                const Record* r = &records[i];
                if (r->kind != RECORD_HIT || r->b != d || r->c / HIT_ENDS != h) continue;
                all += 1.0;
                if (r->c % HIT_ENDS != HIT_FAIR) continue;
                fair += 1.0;
                metres += (double)r->x;
                runs += (double)r->y;
            }
            if (fair == 0.0) continue;
            printf(
                "  %-9s %+3.0f deg %6.0f %4.0f%% %6.1f m %6.3f\n", HARD[h], (double)(d - DIRECTIONS / 2) * 8.0 + 4.0,
                all, 100.0 * fair / all, metres / fair, runs / fair
            );
        }
    }
}

static void print_races(const Record* records, long count)
{
    long fates[RACE_COUNT][FATE_COUNT] = {{0}};
    for (long i = 0; i < count; i++) {
        if (records[i].kind == RECORD_RUNNER) fates[records[i].a][records[i].b]++;
    }
    printf("\n  %-30s %8s %9s %8s %8s %8s\n", "as the hit is read", "runners", "advanced", "stayed", "out", "wounded");
    for (int race = 0; race < RACE_COUNT; race++) {
        long all = 0;
        for (int fate = 0; fate < FATE_COUNT; fate++)
            all += fates[race][fate];
        if (all == 0) continue;
        printf("  %-30s %8ld", RACE_NAMES[race], all);
        for (int fate = 0; fate < FATE_COUNT; fate++)
            printf(" %7.0f%%", 100.0 * (double)fates[race][fate] / (double)all);
        printf("\n");
    }
}

// Both sides play the table many times, each time the best answer to what the other has done so far. How often each
// choice was made tends to the balanced mixture: one choice at all but 100% means there is nothing to mix.
static void balance_the_table(double cell[PITCH_COUNT][2], double pitched[PITCH_COUNT], double* left)
{
    enum { ROUNDS = 40000 };
    double against_pitch[PITCH_COUNT] = {0}, against_leaving[2] = {0};
    int leaves = 0;
    *left = 0.0;
    memset(pitched, 0, PITCH_COUNT * sizeof(pitched[0]));
    for (int round = 0; round < ROUNDS; round++) {
        int pitch = 0;
        for (int p = 0; p < PITCH_COUNT; p++) {
            against_pitch[p] += cell[p][leaves];
            if (against_pitch[p] < against_pitch[pitch]) pitch = p;
        }
        for (int l = 0; l < 2; l++)
            against_leaving[l] += cell[pitch][l];
        leaves = against_leaving[1] > against_leaving[0];
        pitched[pitch] += 1.0 / ROUNDS;
        *left += (double)leaves / ROUNDS;
    }
}

// The standard error of the noisiest cell, when what the position itself was worth is taken out. A table's eight cells
// come one after another from the same position.
static double
noise_of_the_table(const Record* records, long count, int men, double cell[PITCH_COUNT][2], long positions)
{
    enum { CELLS = PITCH_COUNT * 2 };
    double squares[CELLS] = {0}, middle = 0.0, most = 0.0;
    for (int c = 0; c < CELLS; c++)
        middle += cell[c / 2][c % 2] / CELLS;
    for (long i = 0; i + CELLS <= count; i++) {
        const Record* r = &records[i];
        if (r->kind != RECORD_PITCH || r->b != 0 || r->c != 0 || r->a / 9 != men) continue;
        double here = 0.0;
        for (int c = 0; c < CELLS; c++)
            here += (double)r[c].x / CELLS;
        for (int c = 0; c < CELLS; c++) {
            const double off = ((double)r[c].x - here) - (cell[c / 2][c % 2] - middle);
            squares[c] += off * off;
        }
    }
    for (int c = 0; c < CELLS; c++)
        most = fmax(most, squares[c]);
    return (positions > 1) ? sqrt(most / (double)(positions - 1) / (double)positions) : INFINITY;
}

static void print_table(const Record* records, long count)
{
    printf("\n  What is worth what when the runners stay / leave with the pitch, and the balanced mixture.\n");
    printf("  Cells closer than two or three standard errors are the same, and a mixture of them says nothing.\n");
    for (int men = 1; men < 8; men++) {
        double cell[PITCH_COUNT][2] = {{0}}, pitched[PITCH_COUNT], left;
        long positions = 0;
        for (long i = 0; i < count; i++) {
            const Record* r = &records[i];
            if (r->kind != RECORD_PITCH || r->a / 9 != men) continue;
            cell[r->b][r->c] += (double)r->x;
            if (r->b == 0 && r->c == 0) positions++;
        }
        if (positions == 0) continue;
        for (int p = 0; p < PITCH_COUNT; p++) {
            for (int l = 0; l < 2; l++)
                cell[p][l] /= (double)positions;
        }
        balance_the_table(cell, pitched, &left);
        const double noise = noise_of_the_table(records, count, men, cell, positions);
        printf("  %-10s %4ld positions (se %.3f); they leave %.0f%%\n", BASES[men], positions, noise, 100.0 * left);
        for (int p = 0; p < PITCH_COUNT; p++)
            printf("    %-10s %6.3f / %6.3f  %4.0f%%\n", PITCHES[p], cell[p][0], cell[p][1], 100.0 * pitched[p]);
    }
}

static void print_map(const Record* records, long count, int men)
{
    static double sum[SHAPE_COUNT][2][MAP_CELLS];
    static long plays[SHAPE_COUNT][2][MAP_CELLS];
    for (long i = 0; i < count; i++) {
        const Record* r = &records[i];
        if (r->kind != RECORD_CELL) continue;
        sum[r->a][r->c][r->b] += (double)r->x;
        plays[r->a][r->c][r->b]++;
    }
    printf("\n  The worth of a hit with men on %s, in hundredths of a run. Left is minus.\n", BASES[men]);
    for (int shape = 0; shape < SHAPE_COUNT; shape++) {
        for (int with = 0; with < ((men == 0) ? 1 : 2); with++) {
            for (int loft = 0; loft < MAP_LOFTS; loft++) {
                printf(
                    "\n  %s, %s, loft %.0f deg\n   m/s |", SHAPES[shape], with ? "leaving with the pitch" : "staying",
                    (double)MAP_LOFT[loft] * 180.0 / M_PI
                );
                for (int h = 0; h < MAP_HEADINGS; h++)
                    printf("%5.0f", (double)map_hit(h).heading * 180.0 / M_PI);
                for (int p = 0; p < MAP_POWERS; p++) {
                    const int row = (loft * MAP_POWERS + p) * MAP_HEADINGS;
                    printf("\n  %4.0f |", (double)map_hit(row).power * 43.4);
                    for (int h = 0; h < MAP_HEADINGS; h++) {
                        const long n = plays[shape][with][row + h];
                        if (n == 0) {
                            printf("    .");
                        } else {
                            printf("%5.0f", 100.0 * sum[shape][with][row + h] / (double)n);
                        }
                    }
                }
                printf("\n");
            }
        }
    }
}

static void print_usage(const char* prog)
{
    fprintf(
        stderr,
        "Usage: %s values|races|hits|batter|fielder|map|pitch [options]\n"
        "  --level LVL        easy, hard, master, for both sides (default: master)\n"
        "  --thought N        ticks between two hits the ordinary batter pictures (default: the level's own)\n"
        "  --workers N        processes at once (default: the machine's cores)\n"
        "  --games N          half-matches for each worker (default: 1; values, races and hits: 8)\n"
        "  --value-games N    the same, for solving the values first (default: 8)\n"
        "  --hits N           hits the trying batter draws (default: 16)\n"
        "  --repeats N        plays of a choice in the first round (default: 3)\n"
        "  --bases N          map: 1 = first, 2 = second, 4 = third, added up (default: 0)\n"
        "  --seed S           (default: 1)\n",
        prog
    );
}

static bool parse_level(const char* name, AILevel* level)
{
    static const char* const NAMES[] = {"easy", "hard", "master"};
    for (int i = 0; i < 3; i++) {
        if (strcmp(name, NAMES[i]) == 0) {
            *level = (AILevel)i;
            return true;
        }
    }
    return false;
}

static bool parse_args(int argc, char** argv, ForkConfig* cfg)
{
    if (argc < 2) return false;
    int mode = MODE_PITCH;
    while (mode >= 0 && strcmp(argv[1], MODE_NAMES[mode]) != 0)
        mode--;
    if (mode < 0) return false;

    const long cores = sysconf(_SC_NPROCESSORS_ONLN);
    AILevel level = AI_LEVEL_MASTER;
    int thought = 0, seed = 1;
    *cfg = (ForkConfig){.mode = (Mode)mode, .workers = (int)cores, .value_games = 8, .hits = 16, .repeats = 3};
    const struct {
        const char* name;
        int* value;
        int most;
    } numbers[] = {
        {"--thought", &thought, 1000},
        {"--workers", &cfg->workers, MAX_WORKERS},
        {"--games", &cfg->games, 10000},
        {"--value-games", &cfg->value_games, 10000},
        {"--hits", &cfg->hits, (MOST_CHOICES - 1) / 2},
        {"--repeats", &cfg->repeats, 1000},
        {"--bases", &cfg->bases, 7},
        {"--seed", &seed, 1000000},
    };
    for (int i = 2; i + 1 < argc; i += 2) {
        bool known = strcmp(argv[i], "--level") == 0 && parse_level(argv[i + 1], &level);
        for (size_t n = 0; n < sizeof(numbers) / sizeof(numbers[0]); n++) {
            if (strcmp(argv[i], numbers[n].name) != 0) continue;
            *numbers[n].value = atoi(argv[i + 1]);
            known = *numbers[n].value >= 0 && *numbers[n].value <= numbers[n].most;
        }
        if (!known) return false;
    }
    if (argc % 2 != 0) return false; // an option without its value
    if (cfg->workers < 1) cfg->workers = 1;
    if (cfg->workers > MAX_WORKERS) cfg->workers = MAX_WORKERS;
    if (cfg->repeats < 1) cfg->repeats = 1;
    if (cfg->value_games < 1) cfg->value_games = 1;
    if (cfg->games < 1) cfg->games = (cfg->mode <= MODE_HITS) ? 8 : 1;
    cfg->seed = (unsigned int)seed;
    cfg->dials = ai_dials_for_level(level);
    if (thought > 0) cfg->dials.thought_ticks = thought;
    return true;
}

int main(int argc, char** argv)
{
    ForkConfig cfg;
    if (!parse_args(argc, argv, &cfg)) {
        print_usage(argv[0]);
        return 1;
    }
    printf("\nPNB fork — %s, a hit every %d ticks, seed %u\n", MODE_NAMES[cfg.mode], cfg.dials.thought_ticks, cfg.seed);

    long count = 0, seen[SITUATIONS];
    if (cfg.mode > MODE_HITS) {
        Record* steps = play_everywhere(&cfg, MODE_VALUES, cfg.value_games, &count);
        if (!steps) return 1;
        solve_values(steps, count, seen);
        printf("  Both sides ordinary:\n");
        print_runs(steps, count);
        printf(
            "  With the %s:\n", (cfg.mode == MODE_MAP || cfg.mode == MODE_PITCH) ? "trials beside" : "one who tries"
        );
        free(steps);
    }
    Record* records = play_everywhere(&cfg, cfg.mode, cfg.games, &count);
    if (!records) return 1;
    print_runs(records, count);
    if (cfg.mode == MODE_VALUES) {
        solve_values(records, count, seen);
        print_values(seen);
    }
    if (cfg.mode == MODE_RACES) print_races(records, count);
    if (cfg.mode == MODE_HITS) print_hits(records, count);
    if (cfg.mode == MODE_BATTER || cfg.mode == MODE_FIELDER) print_choices(records, count, cfg.mode);
    if (cfg.mode == MODE_MAP) print_map(records, count, cfg.bases);
    if (cfg.mode == MODE_PITCH) print_table(records, count);
    free(records);
    return 0;
}
