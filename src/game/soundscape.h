#ifndef SOUNDSCAPE_H
#define SOUNDSCAPE_H

/*
 * Pure client-side matchday soundscape decision layer.
 *
 * Calm summer stillness is the canvas. Derives crisp physical play effects and the referee's §48
 * whistle signals strictly from TickFacts and const World state, and plays the crowd's applause
 * as the crowd begins each round (crowd.h). Writes nothing to World, includes no audio backend,
 * and is tested headlessly.
 */

#include <stdbool.h>
#include "crowd.h"
#include "tick_outputs.h"
#include "world.h"

#define SOUNDSCAPE_MAX_TRIGGERS 8

typedef enum {
    SOUND_CLIP_BAT_CRACK = 0, // original 2013 data/sounds/swing.wav
    SOUND_CLIP_CATCH = 1, // original 2013 data/sounds/catch.wav
    SOUND_CLIP_SAND_BOUNCE = 2, // dry terracotta-sand ball thud
    SOUND_CLIP_BOARD_KNOCK = 3, // hollow wooden stadium kickboard knock
    SOUND_CLIP_LAKE_SPLASH = 4, // calm Finnish lake plunge + spray
    SOUND_CLIP_APPLAUSE = 5, // full real crowd cheering & applause (runs, kunnari, decisive run)
    SOUND_CLIP_APPLAUSE_SHORT = 6, // brief polite real crowd applause (half-inning end, outs)
    SOUND_CLIP_HUTUNKEITTO_CLACK = 7, // wooden bat-grip tap during hutunkeitto
    // The referee's pea whistle, one clip a §48 signal, kept together from PLAY_STOPS_OR_RESUMES to
    // MATCH_STARTS_OR_ENDS: the backend knows a whistle by that range.
    SOUND_CLIP_WHISTLE_PLAY_STOPS_OR_RESUMES = 8, // peli keskeytyy tai jatkuu: piiip
    SOUND_CLIP_WHISTLE_CATCH = 9, // koppi: pi pi pi pi
    SOUND_CLIP_WHISTLE_BURN = 10, // palo: piip piip
    SOUND_CLIP_WHISTLE_ILLEGAL_HIT = 11, // laiton lyönti: pi piip pi piip pi piip
    SOUND_CLIP_WHISTLE_SIDE_CHANGE = 12, // vuoronvaihto: piiip pi pi pi pi pi
    SOUND_CLIP_WHISTLE_MATCH_STARTS_OR_ENDS = 13, // peli alkaa tai päättyy: piiip piiip piiip
    SOUND_CLIP_COUNT = 14,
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
    const MatchSession* match;
    bool in_match;
    bool paused;
    bool hutunkeitto_step; // captain hand climbed one step in hutunkeitto
    bool crowd_on_stage; // the stands are on the screen beyond live play and clap on: the hutunkeitto, a won match's
                         // ring and last card, or the champions' ceremony
    CrowdAudience audience; // occupied seats, shared with the stadium scene
    CrowdApplause applause; // the crowd's round of applause: its recording plays on the tick the round begins
} SoundscapeInput;

typedef struct {
    unsigned int rng_seed; // Client-local pitch variation, independent of the match
    int bounce_cooldown_ticks;
    bool crowd_ringing;
} SoundscapeState;

void soundscape_init(SoundscapeState* state, unsigned int rng_seed);
void soundscape_reset_match(SoundscapeState* state);
SoundscapeFrame soundscape_step(SoundscapeState* state, const SoundscapeInput* input);

#endif /* SOUNDSCAPE_H */
