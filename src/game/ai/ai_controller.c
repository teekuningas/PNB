#include "ai/ai_controller.h"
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

// Update a mind's per-play sight bias from durable play state: drawn once when a play begins and
// kept until the play settles, with no RNG draws at all when sight_error == 0.0f.
static void update_mind_sight(AIMind* mind, int play_active)
{
    if (!play_active) {
        mind->sight_drawn = 0;
        mind->sight_scale = 1.0f;
        return;
    }
    if (mind->dials.sight_error <= 0.0f) {
        mind->sight_scale = 1.0f;
        return;
    }
    if (!mind->sight_drawn) {
        const float u = (float)seeded_rand(&mind->rng_seed, 1001) / 1000.0f;
        float scale = 1.0f + (2.0f * u - 1.0f) * mind->dials.sight_error;
        if (scale < SIGHT_SCALE_MIN) scale = SIGHT_SCALE_MIN;
        if (scale > SIGHT_SCALE_MAX) scale = SIGHT_SCALE_MAX;
        mind->sight_scale = scale;
        mind->sight_drawn = 1;
    }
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
    const int play_active = pitch_is_being_delivered(match) || rules->between_pitch.bat_outcome != BAT_OUTCOME_NONE ||
                            !ball_is_home(match, field);

    // Each side is handed ONLY its own mind and its own channel. The captain plans from the World,
    // law, and its own hit memory; the hands carry out the plain plan without seeing the memory.
    if (team_is_ai(catching_control)) {
        AIMind* mind = &ai->minds[catching_team];
        update_mind_sight(mind, play_active);
        ai_captain_observe_hit(match, rules, field, mind);
        const bool ready = catching_ai_ready_to_pitch(match, field, &rules->referee, &rules->half_inning, mind);
        const AICatchingPlan plan = ai_captain_plan_catching(mind, ready);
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
            .ball_holder_id = -1,
            .ball_held_ticks = 0,
            .memory = {0},
            .swing = {0},
        };
    }
}
