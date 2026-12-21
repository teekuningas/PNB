#ifndef SEASON_CHAMPIONS_MENU_H
#define SEASON_CHAMPIONS_MENU_H

// The Hall of Fame page, Mestarit: every finished season's champions on this machine, newest first, each with its
// final, its runners-up and the squad's best player by the tehotilasto. Read-only; Back returns to the front door.

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "render.h"
#include "ui_scaffold.h"

typedef struct {
    UiScaffold at;
    UiRect viewport;
    float row_h;
    float row_gap;
    float content_h;
    int wide_card;
    int has_scrollbar;
} SeasonChampionsLayout;

SeasonChampionsLayout season_champions_layout(int count, const UiFrame* ui);
UiRect season_champions_row_rect(const SeasonChampionsLayout* layout, float scroll_y, int shown);

// Reads the Hall of Fame as it stands on this machine.
void enter_season_champions(SeasonChampionsState* state);
// Up and Down scroll a list too long for the page; Back leaves it.
ScreenResult update_season_champions(
    SeasonChampionsState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui
);
void draw_season_champions(
    const SeasonChampionsState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang
);

// Enshrine a finished season's champions in this machine's Hall of Fame, once: a season already there keeps its
// one row. Called as their ceremony opens.
void season_champions_enshrine(const Season* season);

#endif /* SEASON_CHAMPIONS_MENU_H */
