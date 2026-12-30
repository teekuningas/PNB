#ifndef PLAY_JUDGE_H
#define PLAY_JUDGE_H

// The judge of a play, one for both teams' controllers: who wins the race between a runner and the ball, and what the
// answer is worth. It reads the world and works everything out afresh; it remembers nothing and decides nothing. The
// fielding side asks where to throw, the batting side who should run and which hit to try, and since both ask the same
// judge, what one side hopes for is exactly what the other fears.

#include <stdbool.h>
#include "field.h"
#include "rules_state.h"
#include "world.h"

// What the players are worth where they stand, in runs. Measured, not chosen: how often a runner who reached each base
// came home in AI matches (tools/balance prints it as "Worth of a runner"). Play changes little when they are off.
// Taken when the game scored as the real one does, and to be taken again once it does so with the formations.
#define VALUE_AT_FIRST 0.18f
#define VALUE_AT_SECOND 0.26f
#define VALUE_AT_THIRD 0.42f
// What the batter still has at the plate, for each pitch he may yet swing at. Chosen, and as little felt.
#define VALUE_OF_A_TRY 0.06f

// The soonest the fielding side can hold the ball at a base, and the power a throw there needs.
typedef struct {
    float ticks;
    float power;
    bool on_foot; // quicker carried there than thrown
    float throw_ticks; // windup + flight for the chosen throw (from `from_tick`)
    float receiver_ticks; // when somebody else is there to take a throw
} BallToBase;

typedef struct {
    BallToBase to[BASE_COUNT];
    float koppi_ticks; // until the hit in the air is caught before it lands; 0 when it will not be
} BallClock;

// How soon a man at `from` with this throwing arm, the ball just taken into his hand, gets it to `base`: the best
// throw, or the walk when that is quicker, and never before somebody is there to take it.
BallToBase ball_to_base(
    const MatchSession* match, const FieldPositions* field, int thrower, Vector3D from, float from_tick, BaseID base
);

// The same for every base, wherever the ball is now: in a hand, on its way to a base, or loose.
BallClock read_ball_clock(const MatchSession* match, const FieldPositions* field);
// Same, computing throws only for bases present in `base_mask` (bit `1u << base`).
BallClock read_ball_clock_for(const MatchSession* match, const FieldPositions* field, unsigned base_mask);

// Scale a ball clock by a mind's per-play sight factor (1.0f = exact reading).
static inline BallClock ball_clock_with_sight(BallClock clock, float scale)
{
    if (scale <= 0.0f || scale == 1.0f) return clock;
    for (int base = BASE_HOME; base < BASE_COUNT; base++) {
        clock.to[base].ticks *= scale;
    }
    clock.koppi_ticks *= scale;
    return clock;
}

// What the batting side has at stake besides the runners.
typedef struct {
    int tries_left; // pitches the batter may still swing at after this play; with none he has to run on a hit
    bool contest; // the home-run contest: one runner, and nothing counts but his coming home
} BattingStake;

// Who should run, by player: going on, or staying on (or going back to) the base he has. The answer weighs every set of
// runners who can go together; its worth is what the batting side has on the bases afterwards, in runs.
typedef struct {
    bool goes[TOTAL_PLAYERS];
    float worth;
} RunningPlan;

RunningPlan judge_running(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const BallClock* clock,
    BattingStake stake
);

// What the batting side has after an illegal hit: everybody is back where he was (or the half-inning ends
// on a 3rd-strike foul with two outs, §29 / §12).
float worth_after_laiton(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, BattingStake stake
);

// The base the fielding side should attack: the most valuable burnable runner (or a §20(3) pickoff at
// a runner's own base when `allow_pickoff` is true and the ball beats him back), respecting legal base
// safety (§20/§36) and 2-out priority (§12). BASE_NONE when nobody can be had.
BaseID judge_best_burn(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, const BallClock* clock,
    bool allow_pickoff
);

// How many ticks a batting player needs to the base after the one he left, by the way he has to run, and back to it.
float runner_ticks_forward(const MatchSession* match, const FieldPositions* field, int runner);
float runner_ticks_back(const MatchSession* match, const FieldPositions* field, int runner);

#endif /* PLAY_JUDGE_H */
