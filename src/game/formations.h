#ifndef FORMATIONS_H
#define FORMATIONS_H

// Fielding formations and defensive post assignments (§7).
//
// A formation is only where each defensive post stands: pure data derived from who is on base (or the
// catching team's explicit override, such as all men at the edges). Post 0 (lukkari) always stands at the
// pitching plate; posts 1..8 take their places from the real game's basic patterns.
// Pure and stateless: both live fielding (fielding.c) and resets/returns (game_reset.c, return_play.c) read
// the same coordinates.

#include <stdbool.h>
#include "field.h"
#include "rules_state.h"
#include "team_data.h"
#include "world.h"

typedef enum {
    FORMATION_PATTERN_EMPTY = 0, // nobody on base (0-tilanne): guard bunts and 1st base
    FORMATION_PATTERN_FIRST = 1, // runner on 1st only (1-tilanne)
    FORMATION_PATTERN_SECOND = 2, // runner on 2nd, not 3rd (2-tilanne / 1-2)
    FORMATION_PATTERN_THIRD = 3, // runner on 3rd / full bases (takatilanne / contest)
    FORMATION_PATTERN_EDGES = 4, // all men along the sidelines and back line
} FormationPattern;

// Which concrete pattern applies for this base occupancy and team override.
FormationPattern formation_pattern_for_bases(bool on_first, bool on_second, bool on_third, FieldingFormation choice);

// Which concrete pattern applies after a foul restores runners to `base_at_pitch_start`.
FormationPattern formation_pattern_for_foul(const MatchSession* match, const GameRulesState* rules);

// Where defensive `post` (0..PLAYERS_IN_TEAM-1) stands in `pattern` under `choice` (applying any
// tactical shift on top of the base pattern and keeping every post strictly inside the playing field).
Vector3D formation_post_spot(const FieldPositions* field, FormationPattern pattern, FieldingFormation choice, int post);

// Where defensive `post` (0..PLAYERS_IN_TEAM-1) stands in unshifted `pattern`.
Vector3D formation_post_location(const FieldPositions* field, FormationPattern pattern, int post);

// Where active fielder `fielder` (PlayerId) stands in the current formation.
Vector3D fielder_formation_spot(const MatchSession* match, const FieldPositions* field, int fielder);

// Assign the 9 regulars of `batter_order` to defensive posts 0..8 by their physical attributes (strongest arms
// deep in the kopparit, fastest roamers in the polttajat, remaining regular at lukkari). When `roster` is NULL,
// preserves `batter_order[0..8]`.
void formations_default_posts(
    const int batter_order[ROSTER_SIZE], const PlayerData* roster, int out_posts[PLAYERS_IN_TEAM]
);

// Resolve a team's active defensive posts 0..8 from `team->fielding_order`, falling back to the team's 9
// regulars in `team->batter_order` if `fielding_order` was left unset by a synthetic fixture.
void formations_resolve_posts(const TeamInfo* team, int out_posts[PLAYERS_IN_TEAM]);

#endif /* FORMATIONS_H */
