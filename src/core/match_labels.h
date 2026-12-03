#ifndef MATCH_LABELS_H
#define MATCH_LABELS_H

#include <stddef.h>
#include "i18n.h"
#include "rules_pure/match_phase.h"
#include "team_data.h"

/*
 * What the screens call the parts of a match. One home for each name, so the HUD, the batting
 * order, Hutunkeitto, the period summary and the game over screen can never disagree. Render-free.
 */

/** "1. jakso" / "First period", "Supervuoropari" / "Super inning", "Kotiutuskilpailu" / "Home-run contest". */
const char* match_phase_name(MatchPhaseKind kind, Language lang);

/** The two sides of one match: roster indices into `team_data`, slot 0 being team 1. */
typedef struct {
    const TeamData* team_data;
    int num_teams;
    int team_ids[2];
} MatchTeams;

/**
 * A side as the screens name it: the club's name, or "Name (Team N)" when both sides are the same
 * club, so a mirror match never shows two identical labels. `slot` is 0 (team 1) or 1 (team 2).
 * Falls back to "Team N" without roster data.
 */
void format_team_label(const MatchTeams* teams, int slot, Language lang, char* out, size_t out_size);

#endif /* MATCH_LABELS_H */
