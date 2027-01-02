#include "ai/ai_controller.h"
#include <math.h>
#include <stdbool.h>
#include "actions/pitching_system.h"
#include "ai/ai_captain.h"
#include "ai/ai_memory.h"
#include "ai/batting_ai.h"
#include "ai/catching_ai.h"
#include "base_control.h"
#include "base_logic.h"
#include "field.h"
#include "intents.h"
#include "rng.h"
#include "rules_pure/player_utils.h"
#include "rules_state.h"
#include "world.h"

#define SIGHT_SCALE_MIN 0.4f
#define SIGHT_SCALE_MAX 1.8f

// One standing-lead choice and gather-reaction beat per play, drawn once the previous play has
// settled so a mind never flickers between ticks and both sides can genuinely dare and make mistakes.
static void draw_play_tactics(AIMind* mind)
{
    mind->dare_lead[BASE_FIRST] = 0.0f;
    mind->dare_lead[BASE_SECOND] = 0.0f;
    mind->gather_react_ticks = 999;
    if (!mind->dials.use_tactics) return;

    // Mix safe modest standing leads (35%), moderate dares (45%), and bold dares (20%) so leads vary
    // naturally independent of with_the_pitch and greedy dares carry genuine pickoff risk.
    const int roll1 = seeded_rand(&mind->rng_seed, 100);
    if (roll1 >= 80) {
        mind->dare_lead[BASE_FIRST] = 2.6f + 0.8f * (float)seeded_rand(&mind->rng_seed, 101) / 100.0f;
    } else if (roll1 >= 35) {
        mind->dare_lead[BASE_FIRST] = 1.6f + 0.8f * (float)seeded_rand(&mind->rng_seed, 101) / 100.0f;
    } else {
        mind->dare_lead[BASE_FIRST] = 0.75f;
    }

    const int roll2 = seeded_rand(&mind->rng_seed, 100);
    if (roll2 >= 80) {
        mind->dare_lead[BASE_SECOND] = 4.6f + 1.2f * (float)seeded_rand(&mind->rng_seed, 101) / 100.0f;
    } else if (roll2 >= 35) {
        mind->dare_lead[BASE_SECOND] = 2.8f + 1.4f * (float)seeded_rand(&mind->rng_seed, 101) / 100.0f;
    } else {
        mind->dare_lead[BASE_SECOND] = 1.50f;
    }

    // Human-like reaction time to a pitcher's gather orientation: Master 0.24..0.48 s, Hard 0.36..0.68 s.
    const bool master_sharp = mind->dials.sight_error <= 0.0f;
    const int lo = master_sharp ? 12 : 18;
    const int span = master_sharp ? 13 : 17;
    mind->gather_react_ticks = lo + seeded_rand(&mind->rng_seed, span);
}

static void update_mind_sight(AIMind* mind, bool play_active)
{
    if (play_active) {
        mind->sight_used = 1;
    } else if (mind->sight_used) {
        mind->sight_used = 0;
        mind->sight_drawn = 0;
        mind->tactics_drawn = 0;
    }
    if (!mind->tactics_drawn) {
        draw_play_tactics(mind);
        mind->tactics_drawn = 1;
    }
    if (mind->dials.sight_error <= 0.0f) {
        mind->sight_scale = 1.0f;
        mind->sight_drawn = 0;
        return;
    }
    if (mind->sight_drawn) return;
    const float u = (float)seeded_rand(&mind->rng_seed, 1001) / 1000.0f;
    const float scale = 1.0f + (2.0f * u - 1.0f) * mind->dials.sight_error;
    mind->sight_scale = fminf(fmaxf(scale, SIGHT_SCALE_MIN), SIGHT_SCALE_MAX);
    mind->sight_drawn = 1;
}

void ai_update(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIControllerState* ai,
    IntentChannels* channels
)
{
    // Dead-ball return in progress: no play intents are permitted (mirrors action_invocations.c).
    if (match->return_play.kind != RETURN_NONE) {
        return;
    }

    const int batting_team = get_batting_team_index(&rules->scoreboard);
    const int catching_team = (batting_team + 1) % 2;
    const TeamControlMode batting_control = rules->scoreboard.teams[batting_team].control;
    const TeamControlMode catching_control = rules->scoreboard.teams[catching_team].control;
    const bool play_active = pitch_is_being_delivered(match) || rules->between_pitch.bat_outcome != BAT_OUTCOME_NONE ||
                             !ball_is_home(match, field);

    // Each side is handed ONLY its own mind and its own channel. The captain plans from the World,
    // law, and its own hit memory; the hands carry out the plain plan without seeing the memory.
    if (team_is_ai(catching_control)) {
        AIMind* mind = &ai->minds[catching_team];
        update_mind_sight(mind, play_active);
        ai_captain_observe_hit(match, rules, field, mind);
        const bool ready = catching_ai_ready_to_pitch(match, field, &rules->referee, &rules->half_inning, mind);
        const AICatchingPlan plan = ai_captain_plan_catching(match, rules, mind, ready);
        update_catching_ai(match, rules, field, &plan, mind, &channels->catching);
    }
    if (team_is_ai(batting_control)) {
        AIMind* mind = &ai->minds[batting_team];
        update_mind_sight(mind, play_active);
        const AIBattingPlan plan = ai_captain_plan_batting(match, rules, mind);
        update_batting_ai(match, rules, field, &plan, mind, &channels->batting);
    }
}

void init_ai_controller(AIControllerState* ai, unsigned int rng_seed)
{
    unsigned int master = rng_seed;
    for (int team = 0; team < 2; team++) {
        ai->minds[team] = (AIMind){
            .rng_seed = rng_split(&master),
            .dials = ai_default_dials(),
            .batter_ready_timer = -1,
            .sight_drawn = 0,
            .sight_scale = 1.0f,
            .gather_react_ticks = 24,
            .ball_holder_id = -1,
            .ball_held_ticks = 0,
            .memory = {0},
            .expected_pitch_power = 0.10f,
            .expected_vaara_rate = 0.15f,
            .expected_leave_rate = 0.50f,
            .pitch_height_observed = 0,
            .leave_observed = 0,
            .swing = {0},
        };
    }
}
