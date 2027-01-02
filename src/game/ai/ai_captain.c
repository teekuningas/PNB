#include "ai/ai_captain.h"
#include <math.h>
#include <stddef.h>
#include "ball_physics.h"
#include "base_control.h"
#include "rng.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_batting_order.h"

// Directional and depth zone thresholds for opponent hit-habit tracking.
#define MEMORY_SIDE_ANGLE_RAD 0.18f // |heading| > 0.18 rad (~10.3 deg) counts as left or right pull
#define MEMORY_SHORT_DEPTH_M 26.0f // landing < 26 m from kotiraja = short/bunt
#define MEMORY_DEEP_DEPTH_M 50.0f // landing > 50 m from kotiraja = deep drive / välilyönti past polttolinja

// Soft neutral prior (equivalent to ~4.5 balanced hits) so versatile play never triggers nervous
// shifting, while 5-6 repeated hits into one zone reliably cross the threshold and invite a counter-shift.
#define MEMORY_PRIOR_TOTAL 4.5f
#define MEMORY_SHIFT_THRESHOLD 0.62f

// Pitch height & tactical placement targets:
//   - low (~2.9–3.4 m): fast workhorse strike that burns steals to 1st;
//   - half-high / puolikorkea (~4.5 m): sharpens loft spread against fast empty-field batters while still
//     burning speeds 1–4;
//   - tolppa (~8.5–9.5 m): doubles swing loft spread against slow empty-field batters (speed <= 2);
//   - tactical väärä (+x toward poised lukkari): hunts runners leaving with the pitch when balls == 0.
#define PITCH_LOW_MIN 0.08f
#define PITCH_LOW_SPAN 0.04f
#define PITCH_HALF_MIN 0.36f
#define PITCH_HALF_SPAN 0.12f
#define PITCH_EASY_MIN 0.32f
#define PITCH_EASY_SPAN 0.20f
#define PITCH_TOLPPA_MIN 0.82f
#define PITCH_TOLPPA_SPAN 0.12f
#define PITCH_TACTICAL_WRONG_DIR 0.26f

static float draw_unit(unsigned int* seed)
{
    return (float)seeded_rand(seed, 1001) / 1000.0f;
}

void ai_captain_observe_hit(
    const MatchSession* match, const GameRulesState* rules, const FieldPositions* field, AIMind* mind
)
{
    // Observe whether runners break with the pitch on balls == 0 (pure physical state: runner running
    // forward right after release) so the lukkari tunes tactical väärä frequency to the opponent.
    if (!match->ball.pitch_in_flight) {
        mind->leave_observed = 0;
    } else if (!mind->leave_observed && rules->half_inning.balls == 0) {
        mind->leave_observed = 1;
        bool has_runner = false;
        bool any_left = false;
        for (int b = BASE_FIRST; b <= BASE_THIRD; b++) {
            const int runner = get_base_controller(match, &rules->referee, (BaseID)b);
            if (runner == -1) continue;
            has_runner = true;
            if (match->players[runner].batting.presence.state == PLAYER_STATE_RUNNING &&
                match->players[runner].path.going_forward == 1) {
                any_left = true;
            }
        }
        if (has_runner && mind->dials.memory_decay > 0.0f) {
            mind->expected_leave_rate += 0.30f * ((any_left ? 1.0f : 0.0f) - mind->expected_leave_rate);
        }
    }

    AIHitMemory* mem = &mind->memory;
    if (rules->between_pitch.bat_outcome != BAT_OUTCOME_HIT) {
        mem->hit_observed = 0;
        return;
    }
    if (mem->hit_observed || !match->ball.batted_in_flight) return;
    mem->hit_observed = 1;

    if (mind->dials.memory_decay <= 0.0f) return;

    const float keep = 1.0f - mind->dials.memory_decay;
    mem->left *= keep;
    mem->center *= keep;
    mem->right *= keep;
    mem->short_hit *= keep;
    mem->mid_hit *= keep;
    mem->deep_hit *= keep;

    const Vector3D vel = match->ball.velocity;
    const float heading = atan2f(vel.x, -vel.z);
    if (heading < -MEMORY_SIDE_ANGLE_RAD) {
        mem->left += 1.0f;
    } else if (heading > MEMORY_SIDE_ANGLE_RAD) {
        mem->right += 1.0f;
    } else {
        mem->center += 1.0f;
    }

    const Vector3D lands = ball_landing_point(match->ball, &field->arena);
    const float depth = (field->pitch_plate.z + HOME_LINE_Z) - lands.z;
    if (depth < MEMORY_SHORT_DEPTH_M) {
        mem->short_hit += 1.0f;
    } else if (depth > MEMORY_DEEP_DEPTH_M) {
        mem->deep_hit += 1.0f;
    } else {
        mem->mid_hit += 1.0f;
    }
}

FieldingFormation ai_captain_choose_formation(const AIMind* mind)
{
    switch (mind->dials.robot) {
    case AI_ROBOT_ALWAYS_EDGES:
        return FORMATION_EDGES;
    case AI_ROBOT_ALWAYS_LOW:
    case AI_ROBOT_ALWAYS_TOLPPA:
    case AI_ROBOT_ALWAYS_WRONG:
        return FORMATION_AUTO;
    default:
        break;
    }
    if (!mind->dials.use_tactics || mind->dials.memory_decay <= 0.0f) {
        return FORMATION_AUTO;
    }

    const AIHitMemory* mem = &mind->memory;
    const float prior_each = MEMORY_PRIOR_TOTAL / 3.0f;
    const float dir_total = mem->left + mem->center + mem->right + MEMORY_PRIOR_TOTAL;
    const float dep_total = mem->short_hit + mem->mid_hit + mem->deep_hit + MEMORY_PRIOR_TOTAL;

    const float left_share = (mem->left + prior_each) / dir_total;
    const float right_share = (mem->right + prior_each) / dir_total;
    const float short_share = (mem->short_hit + prior_each) / dep_total;
    const float deep_share = (mem->deep_hit + prior_each) / dep_total;

    FieldingFormation best = FORMATION_AUTO;
    float best_share = MEMORY_SHIFT_THRESHOLD;
    if (short_share > best_share) {
        best_share = short_share;
        best = FORMATION_SHIFT_SHORT;
    }
    if (deep_share > best_share) {
        best_share = deep_share;
        best = FORMATION_SHIFT_DEEP;
    }
    if (left_share > best_share) {
        best_share = left_share;
        best = FORMATION_SHIFT_LEFT;
    }
    if (right_share > best_share) {
        best = FORMATION_SHIFT_RIGHT;
    }
    return best;
}

static void
choose_pitch(const MatchSession* match, const GameRulesState* rules, AIMind* mind, float* out_power, float* out_dir)
{
    if (mind->dials.robot == AI_ROBOT_ALWAYS_LOW) {
        *out_power = PITCH_LOW_MIN;
        *out_dir = 0.0f;
        return;
    }
    if (mind->dials.robot == AI_ROBOT_ALWAYS_TOLPPA) {
        *out_power = PITCH_TOLPPA_MIN + 0.12f;
        *out_dir = 0.0f;
        return;
    }
    if (mind->dials.robot == AI_ROBOT_ALWAYS_WRONG) {
        const bool runners = get_base_controller(match, &rules->referee, BASE_FIRST) != -1 ||
                             get_base_controller(match, &rules->referee, BASE_SECOND) != -1 ||
                             get_base_controller(match, &rules->referee, BASE_THIRD) != -1;
        *out_power = PITCH_LOW_MIN;
        *out_dir = (rules->half_inning.balls == 0 && runners) ? PITCH_TACTICAL_WRONG_DIR : 0.0f;
        return;
    }

    const float u_pick = draw_unit(&mind->rng_seed);
    const float u_h = draw_unit(&mind->rng_seed);

    // Easy captain (use_tactics == 0): forgiving medium-height strikes on the plate, letting runners move
    // and keeping Easy-vs-Easy scoring in real pesäpallo territory.
    if (!mind->dials.use_tactics) {
        *out_power = PITCH_EASY_MIN + u_h * PITCH_EASY_SPAN;
        *out_dir = 0.0f;
        return;
    }

    // Tactical captain (3 rules):
    //   1. Tactical väärä (balls == 0 with runners on base): pitch toward the poised lukkari (+x) to
    //      catch runners leaving with the pitch — especially 3rd→home (instant §33 burn).
    //   2. Empty-field pitch height (balls == 0): full tolppa vs slow batters (speed <= 2), half-high
    //      puolikorkea vs faster batters (speed >= 3).
    //   3. Low legal strike workhorse otherwise (always on balls >= 1 to protect the count).
    const int balls = rules->half_inning.balls;
    const bool on_first = get_base_controller(match, &rules->referee, BASE_FIRST) != -1;
    const bool on_second = get_base_controller(match, &rules->referee, BASE_SECOND) != -1;
    const bool on_third = get_base_controller(match, &rules->referee, BASE_THIRD) != -1;

    if (balls == 0 && (on_first || on_second || on_third)) {
        const float base_prob = on_third ? 0.55f : 0.35f;
        const float wrong_prob = base_prob * mind->expected_leave_rate;
        if (u_pick < wrong_prob) {
            *out_power = PITCH_LOW_MIN;
            *out_dir = PITCH_TACTICAL_WRONG_DIR;
            return;
        }
    } else if (balls == 0 && !on_first && !on_second && !on_third) {
        const int batter = get_active_batter_index(match);
        const int speed = (batter != -1) ? match->players[batter].attributes.speed : 3;
        if (speed <= 2 && u_pick < 0.65f) {
            *out_power = PITCH_TOLPPA_MIN + u_h * PITCH_TOLPPA_SPAN;
            *out_dir = 0.0f;
            return;
        }
        if (speed >= 3 && u_pick < 0.45f) {
            *out_power = PITCH_HALF_MIN + u_h * PITCH_HALF_SPAN;
            *out_dir = 0.0f;
            return;
        }
    }

    *out_power = PITCH_LOW_MIN + u_h * PITCH_LOW_SPAN;
    *out_dir = 0.0f;
}

AICatchingPlan
ai_captain_plan_catching(const MatchSession* match, const GameRulesState* rules, AIMind* mind, bool draw_pitch)
{
    AICatchingPlan plan = {
        .formation = ai_captain_choose_formation(mind),
        .pitch_power = PITCH_LOW_MIN,
        .pitch_direction = 0.0f,
        .pickoff_leads = mind->dials.use_tactics && mind->dials.robot != AI_ROBOT_ALWAYS_LOW &&
                         mind->dials.robot != AI_ROBOT_ALWAYS_WRONG,
        .force_pickoff = mind->dials.robot == AI_ROBOT_ALWAYS_PICKOFF,
    };
    if (draw_pitch && match != NULL && rules != NULL) {
        choose_pitch(match, rules, mind, &plan.pitch_power, &plan.pitch_direction);
    }
    return plan;
}

// Score a legal batter candidate for the current base occupancy, outs, and joker conservation.
// A regular costs no joker; spending a joker must earn a meaningful situational advantage (smaller
// margin required with two outs or a runner on third, so jokers are put to work rather than stranded).
static int score_batter_candidate(
    int speed, int power, bool is_joker, bool on_first, bool on_second, bool on_third, int outs, bool contest
)
{
    int value;
    if (contest || on_third) {
        value = 4 * power + speed; // kotiuttaja
    } else if (on_first || on_second) {
        value = 3 * power + 2 * speed; // vaihtaja
    } else {
        value = 4 * speed + power; // etenijä on empty field
    }
    if (is_joker) {
        const int save_cost = (contest || (on_third && outs >= 1) || outs >= 2) ? 2 : 5;
        value -= save_cost;
    }
    return value;
}

static int choose_batter_slot(const MatchSession* match, const GameRulesState* rules)
{
    int candidates[BATTER_CANDIDATE_MAX];
    const int count = list_batter_candidates(match, &rules->scoreboard, &rules->half_inning, candidates);
    if (count <= 0) return -1;

    const bool on_first = get_base_controller(match, &rules->referee, BASE_FIRST) != -1;
    const bool on_second = get_base_controller(match, &rules->referee, BASE_SECOND) != -1;
    const bool on_third = get_base_controller(match, &rules->referee, BASE_THIRD) != -1;
    const bool contest = rules->scoreboard.period >= 4;
    const int outs = rules->half_inning.outs;
    const int bat_base = team_player_begin(match->batting_team);

    int best_slot = candidates[0];
    int best_score = -1000;
    for (int i = 0; i < count; i++) {
        const int slot = candidates[i];
        const PlayerInfo* p = &match->players[bat_base + slot];
        const bool is_joker = (p->batting.joker != JOKER_REGULAR);
        const int s = score_batter_candidate(
            p->attributes.speed, p->attributes.power, is_joker, on_first, on_second, on_third, outs, contest
        );
        if (s > best_score) {
            best_score = s;
            best_slot = slot;
        }
    }
    return best_slot;
}

AIBattingPlan ai_captain_plan_batting(const MatchSession* match, const GameRulesState* rules, const AIMind* mind)
{
    AIBattingPlan plan = {.batter_slot = -1, .gather_react_ticks = 999};
    if (match->offers.batter_seat == 1) {
        plan.batter_slot = choose_batter_slot(match, rules);
    }
    if (mind->dials.robot == AI_ROBOT_GREEDY_LEAD) {
        plan.lead_metres[BASE_FIRST] = 4.5f;
        plan.lead_metres[BASE_SECOND] = 8.5f;
        plan.gather_react_ticks = 999;
        return plan;
    }
    if (mind->dials.use_tactics) {
        const bool on_second = get_base_controller(match, &rules->referee, BASE_SECOND) != -1;
        const bool on_third = get_base_controller(match, &rules->referee, BASE_THIRD) != -1;
        // Take a standing lead only when the next base is open (never into a blocked base).
        // If the pitcher already threw a pickoff check on this batter, tighten to a safe lead.
        if (rules->half_inning.delay_throw_count == 0) {
            if (!on_second) plan.lead_metres[BASE_FIRST] = mind->dare_lead[BASE_FIRST];
            if (!on_third) plan.lead_metres[BASE_SECOND] = mind->dare_lead[BASE_SECOND];
        } else {
            if (!on_second) plan.lead_metres[BASE_FIRST] = 0.75f;
            if (!on_third) plan.lead_metres[BASE_SECOND] = 1.50f;
        }
        plan.gather_react_ticks = (mind->gather_react_ticks > 0) ? mind->gather_react_ticks : 24;
    }
    switch (mind->dials.robot) {
    case AI_ROBOT_SPAM_LEFT:
        plan.fixed_hit = 1;
        plan.hit = (PicturedHit){.heading = -0.34f, .loft = 0.16f, .power = 0.95f};
        plan.fixed_with_pitch = 1;
        break;
    case AI_ROBOT_SPAM_RIGHT:
        plan.fixed_hit = 1;
        plan.hit = (PicturedHit){.heading = 0.34f, .loft = 0.16f, .power = 0.95f};
        plan.fixed_with_pitch = 1;
        break;
    case AI_ROBOT_ALWAYS_BUNT:
        plan.fixed_hit = 1;
        plan.hit = (PicturedHit){.heading = -0.28f, .loft = -0.10f, .power = 0.22f};
        plan.fixed_with_pitch = 1;
        break;
    case AI_ROBOT_SPAM_DEEP:
        plan.fixed_hit = 1;
        plan.hit = (PicturedHit){.heading = 0.05f, .loft = 0.22f, .power = 1.0f};
        plan.fixed_with_pitch = 1;
        break;
    default:
        break;
    }
    return plan;
}
