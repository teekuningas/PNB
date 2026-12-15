#ifndef RULES_SITUATION_H
#define RULES_SITUATION_H

/*
 * Pure match-situation predicates shared by the client presentation layers (CrowdMood, soundscape,
 * CameraDirector) and available to future rules/AI without duplicating inline base-occupancy scans.
 *
 * Includes only engine-pure headers (`world.h`, `rules_state.h`, `match_phase.h`); writes nothing.
 */

#include <stdbool.h>
#include "rules_state.h"
#include "world.h"

// True when a batting-team runner threatens to score from third base (including Kotiutuskilpailu).
bool has_scoring_threat(const MatchSession* match);

// §40 Ajolähtötilanne: bases loaded — active runners simultaneously on 1st, 2nd, and 3rd base.
bool is_ajolahto(const MatchSession* match);

// True during high-stakes phases: Super Inning, Kotiutuskilpailu, or the final half-inning of a
// regulation period while the score is tied or separated by a single run.
bool is_decisive_moment(const GameRulesState* rules);

// True during the quiet live-play beat from the lukkari's pitch windup through the vertical pitch.
bool is_pitch_hush_active(const MatchSession* match);

#endif /* RULES_SITUATION_H */
