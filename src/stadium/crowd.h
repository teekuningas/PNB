#ifndef CROWD_H
#define CROWD_H

// The crowd in the stands, client-side and GL-free: never included by the simulation engine, never in the World.
//
// One applause, seen and heard. The crowd decides once a tick whether a round of applause begins — on the referee's
// rulings, on the hutunkeitto's winner, and through a won match's celebration — and keeps that round's clock. The
// soundscape plays the round's recording on the tick it begins, and the stands clap it for exactly as long as the
// recording lasts, swelling and fading with it: seated for a polite round, on their feet for a cheer, the glad side's
// supporters first. Between rounds the stands watch quietly, clapping only the *taputus* of a runner on third, and hush
// for a pitch.

#include <stdbool.h>
#include "tick_outputs.h"

typedef enum {
    APPLAUSE_NONE = 0,
    APPLAUSE_POLITE = 1, // applause_short.flac, clapped seated
    APPLAUSE_CHEER = 2, // applause.flac, clapped standing
} ApplauseKind;

// One round of applause, as long as its recording: 2.40 s for a polite round, 5.35 s for a cheer.
#define APPLAUSE_POLITE_TICKS 120
#define APPLAUSE_CHEER_TICKS 268
// A celebration claps on in rounds, the next rising as the last begins to fade (4.2 s into its 5.35 s), so the
// clapping lasts as long as the celebration.
#define CELEBRATION_ROUND_TICKS 210

typedef struct {
    ApplauseKind kind; // APPLAUSE_NONE between rounds
    float strength; // [0, 1]: how loud it sounds, and how many beyond the glad side's supporters join in
    float side; // whose supporters are glad: +1 the home side's, -1 the away side's, 0 the whole ground's
    int ticks; // since the round began: 0 on the tick it begins
    float carried; // how loudly the round it replaced was still clapped, so a round rising under another never dips
} CrowdApplause;

typedef struct {
    CrowdApplause applause;
    float taputus; // [0, 1] rhythmic clapping of the batting side's supporters while a runner threatens from third
    float taputus_side; // whose supporters clap the taputus: +1 the home side's, -1 the away side's
    float hush; // [0, 1] pre-pitch quiet during the lukkari's windup and the pitch's flight
    float clock_seconds; // advances only on ticks that ran, so the stands freeze with a paused match
} CrowdMood;

typedef struct {
    const TickFacts* facts;
    GameEventType announcement;
    int batting_team_slot;
    int scoring_threat; // a runner on 3rd base
    int ajolahto; // §40 bases loaded (1st, 2nd, and 3rd occupied)
    int decisive_moment; // super inning, contest, or tight final half-inning
    int pitch_hush; // lukkari windup or pitch rising/falling in air
    float winner_bias; // +1 while the home side's match win is celebrated, -1 the away side's, 0 otherwise
    int celebration_ticks; // the celebration's clock, counting this tick; 0 when no win is celebrated
    float hutunkeitto_winner_side; // +1 the home captain won the hutunkeitto this tick, -1 the away captain, 0 neither
} CrowdMoodInput;

void crowd_mood_init(CrowdMood* mood);
// The crowd's side of one tick that ran: the round of applause ages and may end, a ruling or the celebration may begin
// a new one, and the taputus and the hush follow the play.
void crowd_mood_after_tick(CrowdMood* mood, const CrowdMoodInput* input);
// True on the tick a round begins: the tick its recording is to be played.
bool crowd_applause_begins(const CrowdApplause* applause);
// How strongly the round is clapped a fraction `sub_tick` past its latest tick, in [0, 1]. It swells, holds and fades
// as its recording does (measured: the cheer is full from 0.4 s to 4.0 s and gone by 5.3 s; the polite round full
// from 0.15 s to 1.4 s and gone by 2.2 s).
float crowd_applause_envelope(const CrowdApplause* applause, float sub_tick);
// A celebration's round at its clock alone, for a celebration that keeps no crowd of its own (the champions'
// ceremony): the cheer it began on its latest round.
CrowdApplause crowd_applause_of_celebration(int celebration_ticks, float side);

#endif /* CROWD_H */
