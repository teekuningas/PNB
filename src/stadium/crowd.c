#include "crowd.h"

#include <stddef.h>

#define TICK_DT_SECONDS 0.02f
// A runner safe on a base is clapped politely, but never as a second round over a round only just begun.
#define EHTIMINEN_LULL_TICKS 45

static float clampf(float v, float lo, float hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static float smoothstepf(float e0, float e1, float x)
{
    const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The shape of each recording's loudness, in ticks: full from `rise` to `hold`, gone by `gone`.
typedef struct {
    float rise;
    float hold;
    float gone;
    int length;
} ApplauseShape;

static ApplauseShape applause_shape(ApplauseKind kind)
{
    if (kind == APPLAUSE_CHEER) return (ApplauseShape){20.0f, 200.0f, 265.0f, APPLAUSE_CHEER_TICKS};
    return (ApplauseShape){8.0f, 70.0f, 110.0f, APPLAUSE_POLITE_TICKS};
}

static float shape_level(ApplauseShape s, float t)
{
    if (t < 0.0f) return 0.0f;
    if (t < s.rise) return smoothstepf(0.0f, s.rise, t);
    if (t < s.hold) return 1.0f;
    return 1.0f - smoothstepf(s.hold, s.gone, t);
}

float crowd_applause_envelope(const CrowdApplause* applause, float sub_tick)
{
    if (applause == NULL || applause->kind == APPLAUSE_NONE) return 0.0f;
    const ApplauseShape s = applause_shape(applause->kind);
    const float t = (float)applause->ticks + sub_tick;
    // A round rising under another grows out of the level the other was clapped at, never from silence.
    const float own = shape_level(s, t);
    return (t < s.rise) ? own + applause->carried * (1.0f - own) : own;
}

bool crowd_applause_begins(const CrowdApplause* applause)
{
    return applause != NULL && applause->kind != APPLAUSE_NONE && applause->ticks == 0;
}

static void begin_round(CrowdApplause* applause, ApplauseKind kind, float strength, float side)
{
    const float carried = crowd_applause_envelope(applause, 0.0f);
    *applause = (CrowdApplause){.kind = kind, .strength = strength, .side = side, .ticks = 0, .carried = carried};
}

CrowdApplause crowd_applause_of_celebration(int celebration_ticks, float side)
{
    if (celebration_ticks <= 0) return (CrowdApplause){0};
    const int round = (celebration_ticks - 1) / CELEBRATION_ROUND_TICKS;
    const float carried =
        (round > 0) ? shape_level(applause_shape(APPLAUSE_CHEER), (float)CELEBRATION_ROUND_TICKS) : 0.0f;
    return (CrowdApplause){
        .kind = APPLAUSE_CHEER,
        .strength = 0.86f,
        .side = side,
        .ticks = (celebration_ticks - 1) % CELEBRATION_ROUND_TICKS,
        .carried = carried,
    };
}

void crowd_mood_init(CrowdMood* mood)
{
    if (mood == NULL) return;
    *mood = (CrowdMood){.taputus_side = 1.0f};
}

// A round about to begin: its kind, how strongly, and whose supporters are glad.
typedef struct {
    ApplauseKind kind;
    float strength;
    float side;
} ApplauseRound;

// The round a referee's announcement begins, if any: runs are cheered by the batting side's supporters, outs, wounds
// and a side retired applauded politely by the fielders', and the match's deciding moment cheered by the winners'.
static ApplauseRound announced_round(const CrowdMoodInput* in, float batting_sign)
{
    const float winners = (in->winner_bias > 0.0f) ? 1.0f : ((in->winner_bias < 0.0f) ? -1.0f : batting_sign);
    switch (in->announcement) {
    case EVENT_DECISIVE_RUN:
    case EVENT_MATCH_ENDING:
        return (ApplauseRound){APPLAUSE_CHEER, 0.86f, winners};
    case EVENT_TWO_RUNS_SCORED:
        return (ApplauseRound){APPLAUSE_CHEER, 0.80f, batting_sign};
    case EVENT_RUN_SCORED:
        return (ApplauseRound){APPLAUSE_CHEER, 0.66f, batting_sign};
    case EVENT_INNING_ENDING:
        return (ApplauseRound){APPLAUSE_POLITE, 0.54f, -batting_sign};
    case EVENT_OUT:
        return (ApplauseRound){APPLAUSE_POLITE, 0.38f, -batting_sign};
    case EVENT_WOUNDED:
        return (ApplauseRound){APPLAUSE_POLITE, 0.34f, -batting_sign};
    default:
        return (ApplauseRound){APPLAUSE_NONE, 0.0f, 0.0f};
    }
}

static void applause_after_tick(CrowdApplause* applause, const CrowdMoodInput* in, float batting_sign)
{
    if (applause->kind != APPLAUSE_NONE) {
        applause->ticks++;
        if (applause->ticks >= applause_shape(applause->kind).length) *applause = (CrowdApplause){0};
    }

    const ApplauseRound announced = announced_round(in, batting_sign);
    const bool celebration_round_due =
        in->celebration_ticks > 0 && (in->celebration_ticks - 1) % CELEBRATION_ROUND_TICKS == 0;
    if (announced.kind != APPLAUSE_NONE) {
        begin_round(applause, announced.kind, announced.strength, announced.side);
    } else if (in->hutunkeitto_winner_side != 0.0f) {
        // The stands greet the captain who won the hutunkeitto, his side's supporters first.
        begin_round(applause, APPLAUSE_POLITE, 0.50f, (in->hutunkeitto_winner_side > 0.0f) ? 1.0f : -1.0f);
    } else if (celebration_round_due) {
        begin_round(applause, APPLAUSE_CHEER, 0.86f, clampf(in->winner_bias, -1.0f, 1.0f));
    } else if (in->facts != NULL && in->facts->verdicts.reached_base_safely &&
               (applause->kind == APPLAUSE_NONE ||
                (applause->kind == APPLAUSE_POLITE && applause->ticks >= EHTIMINEN_LULL_TICKS))) {
        // Ehtiminen: however the runner got there, a hit, a run or a walk.
        begin_round(applause, APPLAUSE_POLITE, 0.34f, batting_sign);
    }
}

void crowd_mood_after_tick(CrowdMood* mood, const CrowdMoodInput* input)
{
    if (mood == NULL) return;
    const CrowdMoodInput empty = {0};
    const CrowdMoodInput* in = (input != NULL) ? input : &empty;
    const float batting_sign = (in->batting_team_slot == 0) ? 1.0f : -1.0f;

    mood->clock_seconds += TICK_DT_SECONDS;
    applause_after_tick(&mood->applause, in, batting_sign);

    // Classic Finnish pesäpallo taputus: the batting side's supporters clap steadily while a runner threatens from
    // third, and the whole stand joins in during §40 ajolähtö or a decisive moment.
    float taputus_goal = 0.0f;
    if (in->scoring_threat) {
        taputus_goal = (in->ajolahto || in->decisive_moment) ? 1.0f : 0.58f;
        mood->taputus_side = batting_sign;
    }
    mood->taputus += (taputus_goal - mood->taputus) * 0.08f;

    // The sacred pre-pitch hush during the lukkari's windup and the pitch's flight; contact snaps it open.
    const float hush_goal = (in->pitch_hush && !(in->facts != NULL && in->facts->bat_met_ball)) ? 1.0f : 0.0f;
    const float hush_rate = (hush_goal > mood->hush) ? 0.22f : 0.30f;
    mood->hush = clampf(mood->hush + (hush_goal - mood->hush) * hush_rate, 0.0f, 1.0f);
}
