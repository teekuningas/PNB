#include "soundscape.h"

#include <math.h>
#include <stddef.h>

#define BOUNCE_COOLDOWN_TICKS 4
#define SHORT_APPLAUSE_COOLDOWN_TICKS 45
// A celebration's applause starts again as the recording's last round begins to fade (4.2 s into its 5.35 s), so one
// round rises under the other's tail and the clapping lasts as long as the celebration.
#define CELEBRATION_APPLAUSE_PERIOD_TICKS 210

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

// A celebration is applauded from its own clock: on its first tick, and again each time a round begins to fade.
static bool celebration_round_due(int celebration_ticks)
{
    return celebration_ticks > 0 && (celebration_ticks - 1) % CELEBRATION_APPLAUSE_PERIOD_TICKS == 0;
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
        const bool celebrating = input->celebrating && !input->paused;
        if (state->crowd_ringing && !celebrating) {
            frame.stop_crowd = true;
            state->crowd_ringing = false;
        }
        if (!input->in_match && input->hutunkeitto_step) {
            push_trigger(&frame, SOUND_CLIP_HUTUNKEITTO_CLACK, 0.45f, jitter_pitch(state, 0.05f));
        }
        // The stands greet the hutunkeitto's winner politely. It rings out by itself: the screens before a match
        // stop only a crowd that was ringing in it.
        if (!input->in_match && input->hutunkeitto_decided) {
            push_trigger(&frame, SOUND_CLIP_APPLAUSE_SHORT, 0.50f, jitter_pitch(state, 0.03f));
        }
        // The match's last card and the champions' ceremony keep the clapping going; leaving them stops it.
        if (celebrating && celebration_round_due(input->celebration_ticks)) {
            push_trigger(&frame, SOUND_CLIP_APPLAUSE, 0.86f, jitter_pitch(state, 0.02f));
            state->crowd_ringing = true;
        }
        return frame;
    }

    if (state->bounce_cooldown_ticks > 0) {
        state->bounce_cooldown_ticks--;
    }
    if (state->short_applause_cooldown_ticks > 0) {
        state->short_applause_cooldown_ticks--;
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
            push_trigger(&frame, signal, 0.31f, jitter_pitch(state, 0.01f));
        }
    }

    // 3. Real recorded crowd applause: runs get the longer full cheer; outs, haava, inning ends, vapaataival, and safe
    //    base advances get brief polite applause (throttled so simultaneous base advances don't stutter).
    bool cheered_this_tick = false;
    switch (input->announcement) {
    case EVENT_DECISIVE_RUN:
    case EVENT_MATCH_ENDING:
        push_trigger(&frame, SOUND_CLIP_APPLAUSE, 0.86f, 1.02f * jitter_pitch(state, 0.02f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
        break;
    case EVENT_INNING_ENDING:
        push_trigger(&frame, SOUND_CLIP_APPLAUSE_SHORT, 0.54f, jitter_pitch(state, 0.025f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
        break;
    case EVENT_TWO_RUNS_SCORED:
        push_trigger(&frame, SOUND_CLIP_APPLAUSE, 0.80f, 1.01f * jitter_pitch(state, 0.02f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
        break;
    case EVENT_RUN_SCORED:
        push_trigger(&frame, SOUND_CLIP_APPLAUSE, 0.66f, jitter_pitch(state, 0.03f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
        break;
    case EVENT_OUT:
        push_trigger(&frame, SOUND_CLIP_APPLAUSE_SHORT, 0.38f, jitter_pitch(state, 0.03f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
        break;
    case EVENT_WOUNDED:
        push_trigger(&frame, SOUND_CLIP_APPLAUSE_SHORT, 0.34f, jitter_pitch(state, 0.03f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
        break;
    default:
        break;
    }

    // The winners' ring is applauded on: the announcement that decided the match was its first round.
    if (!cheered_this_tick && celebration_round_due(input->celebration_ticks)) {
        push_trigger(&frame, SOUND_CLIP_APPLAUSE, 0.86f, jitter_pitch(state, 0.02f));
        state->crowd_ringing = true;
        state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        cheered_this_tick = true;
    }

    if (!cheered_this_tick && state->short_applause_cooldown_ticks == 0) {
        if (input->free_walk_awarded) {
            push_trigger(&frame, SOUND_CLIP_APPLAUSE_SHORT, 0.42f, jitter_pitch(state, 0.03f));
            state->crowd_ringing = true;
            state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        } else if (input->facts != NULL && input->facts->verdicts.reached_base_safely) {
            push_trigger(&frame, SOUND_CLIP_APPLAUSE_SHORT, 0.34f, jitter_pitch(state, 0.03f));
            state->crowd_ringing = true;
            state->short_applause_cooldown_ticks = SHORT_APPLAUSE_COOLDOWN_TICKS;
        }
    }

    return frame;
}
