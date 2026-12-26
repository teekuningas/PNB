#ifndef RESULT_CARD_H
#define RESULT_CARD_H

// What a match has come to, on a low card over the field: a headline, who plays whom, and the runs of each phase
// played. The break between periods and the end of the match show the same card; the way on stands in its own corner.

#include "i18n.h"
#include "match_labels.h"
#include "rules_pure/match_phase.h"
#include "ui_layout.h"

// `phase_runs` is indexed by MatchPhaseKind; the contest's row is the total over its rounds.
typedef struct {
    int phase_runs[4][2];
    MatchPhaseKind first;
    MatchPhaseKind last;
} ResultPhases;

typedef struct {
    UiRect card;
    UiRect headline;
    UiRect matchup;
    UiRect phase[4]; // from the first phase shown on: side by side, or one under another
    UiTextSize phase_size; // one for all of them, the size at which the longest fits
} ResultCardLayout;

ResultCardLayout result_card_layout(const UiFrame* ui, const ResultPhases* phases, Language lang);

void draw_result_card(
    const UiFrame* ui, const char* headline, const MatchTeams* teams, const ResultPhases* phases, Language lang
);

#endif /* RESULT_CARD_H */
