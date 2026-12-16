#ifndef SOUNDSCAPE_H
#define SOUNDSCAPE_H

/*
 * Pure client-side matchday soundscape decision layer.
 *
 * Calm summer stillness is the canvas. Derives crisp physical play effects, Finnish referee
 * pea-whistles, and natural recorded crowd applause reactions strictly from TickFacts,
 * referee announcements, and const World state. Writes nothing to World, includes no audio
 * backend, and is tested headlessly.
 */

#include <stdbool.h>
#include <stdint.h>
#include "tick_outputs.h"
#include "world.h"

#define SOUNDSCAPE_MAX_TRIGGERS 8

typedef enum {
    SOUND_CLIP_BAT_CRACK = 0, // original 2013 data/sounds/swing.wav
    SOUND_CLIP_CATCH = 1, // original 2013 data/sounds/catch.wav
    SOUND_CLIP_SAND_BOUNCE = 2, // dry terracotta-sand ball thud
    SOUND_CLIP_BOARD_KNOCK = 3, // hollow wooden stadium kickboard knock
    SOUND_CLIP_LAKE_SPLASH = 4, // calm Finnish lake plunge + spray
    SOUND_CLIP_WHISTLE_SHORT = 5, // referee pea-whistle single pip (out / foul)
    SOUND_CLIP_WHISTLE_LONG = 6, // referee pea-whistle double cadence (half-inning / match end)
    SOUND_CLIP_APPLAUSE = 7, // full real crowd cheering & applause (runs, kunnari, decisive run)
    SOUND_CLIP_APPLAUSE_SHORT = 8, // brief polite real crowd applause (half-inning end, outs)
    SOUND_CLIP_HUTUNKEITTO_CLACK = 9, // wooden bat-grip tap during hutunkeitto
    SOUND_CLIP_COUNT = 10,
} SoundClipKind;

typedef struct {
    SoundClipKind clip;
    float gain;
    float pitch;
} SoundTrigger;

typedef struct {
    SoundTrigger triggers[SOUNDSCAPE_MAX_TRIGGERS];
    int trigger_count;
    bool stop_crowd; // silence ringing crowd applause cleanly on pause or leaving match
} SoundscapeFrame;

typedef struct {
    const TickFacts* facts;
    GameEventType announcement;
    const MatchSession* match;
    bool in_match;
    bool paused;
    bool hutunkeitto_step; // captain hand climbed one step in hutunkeitto
    bool hutunkeitto_decided; // the climb reached the bat's knob: a captain has won the hutunkeitto
    bool celebrating; // a win is being celebrated: the winners' ring and the match's last card, or the champions'
                      // ceremony. The crowd claps on until it ends.
    int celebration_ticks; // the celebration's clock: ticks it has run, counting this one (0 on a tick it opened in)
    bool runner_advanced; // batting runner safely reached 1st, 2nd, or 3rd base this tick
    bool free_walk_awarded; // vapaataival (free walk) granted this tick
} SoundscapeInput;

typedef struct {
    uint32_t rng; // client-local micro-variation LCG (never touches engine RNG)
    int bounce_cooldown_ticks;
    int short_applause_cooldown_ticks;
    bool crowd_ringing;
} SoundscapeState;

void soundscape_init(SoundscapeState* state);
void soundscape_reset_match(SoundscapeState* state);
SoundscapeFrame soundscape_step(SoundscapeState* state, const SoundscapeInput* input);

#endif /* SOUNDSCAPE_H */
