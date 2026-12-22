#include "player_table.h"

#include <stdio.h>
#include "ui_draw.h"

#define TABLE_PAD 12.0f
#define TABLE_HEADER 26.0f
#define TABLE_BENEATH_HEADER 8.0f // clear of the first row's focus ring
#define TABLE_COLUMN_GAP 14.0f
// A row narrower than this has no room for a name beside its ratings.
#define TABLE_ROW_LEAST 460.0f
// A name of eleven letters, every shipped surname, keeps its room before a rating keeps its bar.
#define TABLE_NAME_LEAST_EM 5.5f

// Where a row's cells stand, by the row alone: the header's words use the same cut, so they stand over their columns.
typedef struct {
    UiRect place;
    UiRect name;
    UiRect speed;
    UiRect power;
    UiRect note;
    int bars; // the ratings have room for their bars; where they do not, they stand as numbers and their column names
              // step aside
} RowCells;

static RowCells row_cells(UiRect row, float note_w, const UiMetrics* metrics)
{
    const float gap = 12.0f;
    const UiTextSize label = ui_text(metrics, UI_TEXT_LABEL);
    const float share = 0.17f * (row.w - note_w);
    const float wanted = share > 180.0f ? 180.0f : share;
    // What the row has for its ratings once the place, the note, the gaps and the least name are taken.
    const float fixed = 2.0f * gap + 40.0f + 0.5f * gap + (note_w > 0.0f ? note_w + gap : 0.0f) + 2.0f * gap;
    const float left = 0.5f * (row.w - fixed - TABLE_NAME_LEAST_EM * label.units);
    const float number_w = ui_rating_number_width(label, 0);
    float rating_w = wanted < left ? wanted : left;
    RowCells cells;
    cells.bars = rating_w >= number_w + 0.5f * label.units;
    if (!cells.bars) rating_w = number_w;
    const UiCut place = ui_cut_left((UiRect){row.x + gap, row.y, row.w - 2.0f * gap, row.h}, 40.0f, 0.5f * gap);
    const UiCut note = note_w > 0.0f ? ui_cut_right(place.rest, note_w, gap) : (UiCut){{0}, place.rest};
    const UiCut power = ui_cut_right(note.rest, rating_w, gap);
    const UiCut speed = ui_cut_right(power.rest, rating_w, gap);
    cells.place = place.strip;
    cells.note = note.strip;
    cells.power = power.strip;
    cells.speed = speed.strip;
    cells.name = speed.rest;
    return cells;
}

static UiGrid rows_in(UiRect room, const UiMetrics* metrics)
{
    return ui_grid_fitted(room, ROSTER_SIZE, TABLE_ROW_LEAST, ui_row_height(metrics), TABLE_COLUMN_GAP, UI_ROW_GAP, 1);
}

// The height that shows every player at once in a room `w` wide.
static float player_table_height(const UiMetrics* metrics, float w)
{
    // A room of no height folds the rows as far as its width lets them.
    const UiGrid folded = rows_in((UiRect){0.0f, 0.0f, w - 2.0f * TABLE_PAD, 0.0f}, metrics);
    return ui_grid_content_height(&folded) + TABLE_HEADER + TABLE_BENEATH_HEADER + 2.0f * TABLE_PAD;
}

static PlayerTable player_table(const UiMetrics* metrics, UiRect room, float note_w)
{
    const UiRect inner = ui_inset(room, TABLE_PAD);
    const UiCut named = ui_cut_top(inner, TABLE_HEADER, TABLE_BENEATH_HEADER);
    PlayerTable table = {.panel = room, .header = named.strip, .rows = rows_in(named.rest, metrics), .note_w = note_w};
    if (ui_grid_content_height(&table.rows) > named.rest.h) {
        table.header = (UiRect){0};
        table.rows = rows_in(inner, metrics);
    }
    // The panel is as tall as its rows, and rests in what room there is.
    const float spare = table.rows.viewport.h - ui_grid_content_height(&table.rows);
    if (spare > 0.0f) {
        table.panel = ui_rest(room, room.h - spare);
        const float down = table.panel.y - room.y;
        table.header.y += down;
        table.rows.viewport.y += down;
        table.rows.viewport.h -= spare;
    }
    return table;
}

// Past this width a row's name and its ratings drift too far apart to read as one line.
#define LINE_UP_MOST_WIDTH 1360.0f

LineUpLayout line_up_layout(const UiFrame* ui, float note_w)
{
    const float across = ui->safe.w - 2.0f * ui_margin(ui);
    const UiScaffoldNeeds needs = {
        .most_w = LINE_UP_MOST_WIDTH,
        .body_h = player_table_height(&ui->metrics, across < LINE_UP_MOST_WIDTH ? across : LINE_UP_MOST_WIDTH),
        .dock_rows = 1,
    };
    LineUpLayout layout = {.at = ui_scaffold(ui, &needs)};
    layout.table = player_table(&ui->metrics, layout.at.body, note_w);
    return layout;
}

void line_up_focus_items(
    const LineUpLayout* layout, const UiScrollState* scroll, int focus, int can_continue,
    UiFocusItem items[LINE_UP_FOCUS_COUNT]
)
{
    ui_grid_focus_items(&layout->table.rows, scroll, focus, items);
    items[LINE_UP_FOCUS_CONTINUE] = (UiFocusItem){layout->at.way_on, can_continue};
}

void draw_player_table_header(const PlayerTable* table, const UiMetrics* metrics, Language lang)
{
    if (table->header.h <= 0.0f) return;
    const UiTextSize size = ui_text(metrics, UI_TEXT_CAPTION);
    const float cy = table->header.y + 0.5f * table->header.h;
    const int per_column = (table->rows.count + table->rows.columns - 1) / table->rows.columns;
    for (int column = 0; column < table->rows.columns; column++) {
        const RowCells cells = row_cells(ui_grid_item(&table->rows, NULL, column * per_column), table->note_w, metrics);
        ui_draw_words_left(i18n_get(lang, STR_COL_NAME), cells.name.x, cy, cells.name.w, size, 0);
        if (cells.bars) {
            ui_draw_words_left(i18n_get(lang, STR_COL_SPEED), cells.speed.x, cy, cells.speed.w, size, 0);
            ui_draw_words_left(i18n_get(lang, STR_COL_POWER), cells.power.x, cy, cells.power.w, size, 0);
        }
        if (table->note_w > 0.0f) {
            ui_draw_words_left(i18n_get(lang, STR_COL_ROLE), cells.note.x, cy, cells.note.w, size, 0);
        }
    }
}

void draw_player_row(
    const PlayerTable* table, UiRect row, const PlayerRow* player, const UiMetrics* metrics, int light, Language lang
)
{
    const UiTextSize size = ui_text(metrics, UI_TEXT_LABEL);
    const RowCells cells = row_cells(row, table->note_w, metrics);
    const float cy = row.y + 0.5f * row.h;
    char place[8];
    snprintf(place, sizeof(place), "%d.", player->place + 1);
    const char* shown = player->place < PLAYERS_IN_TEAM ? place : i18n_get(lang, STR_JOKER_SHORT);
    ui_draw_words_left(shown, cells.place.x, cy, cells.place.w, size, light);
    ui_draw_words_left(player->name, cells.name.x, cy, cells.name.w, size, light);
    ui_draw_rating(cells.speed, (float)player->speed, 0, 0, size, light);
    ui_draw_rating(cells.power, (float)player->power, 0, 1, size, light);
    if (player->note != NULL) ui_draw_words_left(player->note, cells.note.x, cy, cells.note.w, size, light);
}
