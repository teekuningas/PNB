#include "soundscape.h"

#include <math.h>
#include <stddef.h>

#define BOUNCE_COOLDOWN_TICKS 4

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float jitter_pitch(SoundscapeState* state, float span)
{
    state->rng = state->rng * 1664525u + 1013904223u;
    const float u = (float)((state->rng >> 8) & 0xFFFFu) / 65535.0f;
    return 1.0f + (u * 2.0f - 1.0f) * span;
}

static void push_trigger(SoundscapeFrame* frame, SoundClipKind clip, float gain, float pitch)
{
    if (frame->trigger_count >= SOUNDSCAPE_MAX_TRIGGERS) return;
    frame->triggers[frame->trigger_count++] = (SoundTrigger){
        .clip = clip,
        .gain = clampf(gain, 0.0f, 1.0f),
        .pitch = clampf(pitch, 0.5f, 2.0f),
    };
}

void soundscape_init(SoundscapeState* state)
{
    if (state == NULL) return;
    *state = (SoundscapeState){
        .rng = 0x504E4216u,
    };
}

void soundscape_reset_match(SoundscapeState* state)
{
    if (state == NULL) return;
    const uint32_t rng = (state->rng != 0u) ? state->rng : 0x504E4216u;
    *state = (SoundscapeState){
        .rng = rng,
    };
}

// The crowd's round of applause, on the tick it begins: its own recording, as loud as the round is strong. The crowd
// decides the round (crowd.c) and claps it for as long as this recording lasts, so what is seen and heard is one.
static void play_applause(SoundscapeFrame* frame, SoundscapeState* state, const CrowdApplause* applause)
{
    if (!crowd_applause_begins(applause)) return;
    const SoundClipKind clip = (applause->kind == APPLAUSE_CHEER) ? SOUND_CLIP_APPLAUSE : SOUND_CLIP_APPLAUSE_SHORT;
    push_trigger(frame, clip, applause->strength, jitter_pitch(state, 0.03f));
    state->crowd_ringing = true;
}

static float ball_speed(const MatchSession* match)
{
    if (match == NULL) return 0.5f;
    const Vector3D v = match->ball.velocity;
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

// §48: the referee's whistle. One referee blows one signal a tick, and when a tick reaches several verdicts it is the
// one that says the most: an end says everything before it (the third palo is whistled as the side change), and
// otherwise the play is told in its own order — the hit judged, the catch, a burn — so a third-strike laiton is
// whistled as the laiton it is. The match opens with the call it ends with; play resuming after a break gets its
// own. A run, a pair change, a strike or a ball is never whistled.
static bool whistle_signal(const TickFacts* facts, SoundClipKind* signal)
{
    const RefereeVerdicts* v = &facts->verdicts;
    if (v->match_over || facts->field_entered == FIELD_ENTRY_MATCH_BEGINS) {
        *signal = SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS;
    } else if (v->half_inning_over) {
        *signal = SOUND_CLIP_WHISTLE_SIDE_CHANGE;
    } else if (v->illegal_hit) {
        *signal = SOUND_CLIP_WHISTLE_ILLEGAL_HIT;
    } else if (v->catch_confirmed) {
        *signal = SOUND_CLIP_WHISTLE_CATCH;
    } else if (v->burn) {
        *signal = SOUND_CLIP_WHISTLE_BURN;
    } else if (facts->field_entered == FIELD_ENTRY_PLAY_RESUMES) {
        *signal = SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES;
    } else {
        return false;
    }
    return true;
}

SoundscapeFrame soundscape_step(SoundscapeState* state, const SoundscapeInput* input)
{
    SoundscapeFrame frame = {0};
    if (state == NULL || input == NULL) return frame;

    if (!input->in_match || input->paused) {
        // Beyond live play the stands clap on only while they are on the screen — the hutunkeitto, a won match's last
        // card, the champions' ceremony — and leaving them, or a pause, stops them.
        const bool crowd_on_stage = input->crowd_on_stage && !input->paused;
        if (state->crowd_ringing && !crowd_on_stage) {
            frame.stop_crowd = true;
            state->crowd_ringing = false;
        }
        if (!input->in_match && input->hutunkeitto_step) {
            push_trigger(&frame, SOUND_CLIP_HUTUNKEITTO_CLACK, 0.45f, jitter_pitch(state, 0.05f));
        }
        if (crowd_on_stage) {
            play_applause(&frame, state, &input->applause);
        }
        return frame;
    }

    if (state->bounce_cooldown_ticks > 0) {
        state->bounce_cooldown_ticks--;
    }

    // 1. Crisp physical play effects from TickFacts (original swing.wav & catch.wav + dry secondary impacts).
    if (input->facts != NULL) {
        if (input->facts->bat_met_ball) {
            const float spd = ball_speed(input->match);
            const float power_t = clampf((spd - 0.20f) / 0.70f, 0.0f, 1.0f);
            push_trigger(
                &frame, SOUND_CLIP_BAT_CRACK, 0.55f + 0.40f * power_t,
                (0.97f + 0.05f * power_t) * jitter_pitch(state, 0.025f)
            );
        }
        if (input->facts->ball_caught) {
            push_trigger(&frame, SOUND_CLIP_CATCH, 0.78f, jitter_pitch(state, 0.03f));
        }
        if (input->facts->ball_bounced_ground && state->bounce_cooldown_ticks == 0) {
            const float spd = ball_speed(input->match);
            const float gain = clampf(0.20f + spd * 0.38f, 0.20f, 0.46f);
            push_trigger(&frame, SOUND_CLIP_SAND_BOUNCE, gain, jitter_pitch(state, 0.06f));
            state->bounce_cooldown_ticks = BOUNCE_COOLDOWN_TICKS;
        }
        if (input->facts->ball_bounced_wall) {
            push_trigger(&frame, SOUND_CLIP_BOARD_KNOCK, 0.48f, jitter_pitch(state, 0.05f));
        }
        if (input->facts->ball_splashed_lake) {
            push_trigger(&frame, SOUND_CLIP_LAKE_SPLASH, 0.74f, jitter_pitch(state, 0.03f));
        }

        // 2. The referee's whistle, from the verdicts the tick reached.
        SoundClipKind signal;
        if (whistle_signal(input->facts, &signal)) {
            push_trigger(&frame, signal, 0.22f, jitter_pitch(state, 0.01f));
        }
    }

    // 3. The crowd's applause: real recordings, a cheer for runs and the match's end, a polite round for outs, a
    //    wound, a side retired and a runner safe on a base.
    play_applause(&frame, state, &input->applause);

    return frame;
}
