#ifndef PLAYER_TABLE_H
#define PLAYER_TABLE_H

// A team's twelve players as a table that a screen chooses from: the batting order, a contest's line-up. The rows fold
// into as many columns as the room asks for, the first column read before the second, and scroll when even that is too
// tall; the column names step aside when the rows need their height. Each screen keeps what choosing a row means.

#include "font.h"
#include "foundation.h"
#include "i18n.h"
#include "ui_layout.h"
#include "ui_scaffold.h"

typedef struct {
    UiRect panel;
    UiRect header; // over the first column of rows; empty when the names have stepped aside
    UiGrid rows;
    float note_w; // the last column, a screen's own; 0 for none
} PlayerTable;

// A screen that is a team's table and Continue: its focus table is the twelve rows, then Continue.
#define LINE_UP_FOCUS_CONTINUE ROSTER_SIZE
#define LINE_UP_FOCUS_COUNT (LINE_UP_FOCUS_CONTINUE + 1)

typedef struct {
    UiScaffold at;
    PlayerTable table;
} LineUpLayout;
LineUpLayout line_up_layout(const UiFrame* ui, float note_w);
void line_up_focus_items(
    const LineUpLayout* layout, const UiScrollState* scroll, int focus, int can_continue,
    UiFocusItem items[LINE_UP_FOCUS_COUNT]
);

typedef struct {
    int place; // from 0; the regulars are numbered, the jokers after them wear their letter
    const char* name;
    int speed;
    int power;
    const char* note; // NULL for none
} PlayerRow;

void draw_player_table_header(const PlayerTable* table, const UiMetrics* metrics, Language lang);
void draw_player_row(
    const PlayerTable* table, UiRect row, const PlayerRow* player, const UiMetrics* metrics, int light, Language lang
);

#endif /* PLAYER_TABLE_H */
