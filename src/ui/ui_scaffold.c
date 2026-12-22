#include "ui_scaffold.h"

#include <stddef.h>
#include <string.h>

// Room for one line of help beneath a body.
#define HINT_LINE 28.0f
// The least room a title reads in, whatever its words: a longer one is cut short, and never moves.
#define TITLE_LEAST 230.0f

#define TAB_GAP 10.0f
#define TAB_TEXT_INSET 20.0f

float ui_labels_least_width(const FontAtlas* atlas, const char* const* labels, int count, UiTextSize size, float inset)
{
    float least = 0.0f;
    for (int i = 0; i < count; i++) {
        if (!labels[i]) continue;
        const unsigned int len = (unsigned int)strlen(labels[i]);
        const float w = font_atlas_measure_width(atlas, labels[i], len, size.least) + inset;
        if (w > least) least = w;
    }
    return least;
}

UiTabs ui_tabs(const UiFrame* ui, const FontAtlas* atlas, const char* const* labels, int count)
{
    const UiTextSize size = ui_text(&ui->metrics, UI_TEXT_LABEL);
    const float least = ui_labels_least_width(atlas, labels, count, size, TAB_TEXT_INSET);
    const float across = ui->safe.w - 2.0f * ui_margin(ui);
    int rows = 1;
    while (rows < count) {
        const int columns = (count + rows - 1) / rows;
        if ((float)columns * (least + TAB_GAP) - TAB_GAP <= across) break;
        rows++;
    }
    return (UiTabs){
        .count = count,
        .least_w = (float)count * (least + TAB_GAP) - TAB_GAP,
        .columns_beneath = (count + rows - 1) / rows,
        .beneath_h = ui_grid_height(rows, 1, ui_control_height(&ui->metrics), TAB_GAP),
    };
}

UiTabStripSpec ui_tabs_spec(const UiTabs* tabs, const UiScaffold* at)
{
    return (UiTabStripSpec){
        .bounds = at->heading,
        .count = tabs->count,
        .gap = TAB_GAP,
        .columns = at->tabs_beneath ? tabs->columns_beneath : 0,
    };
}

UiScaffold ui_scaffold(const UiFrame* ui, const UiScaffoldNeeds* needs)
{
    const UiTabs* tabs = needs->tabs;
    const float margin = ui_margin(ui);
    const float control_h = ui_control_height(&ui->metrics);
    const UiRect back = ui_back_button_rect(ui);
    const float left = back.x + back.w + UI_GAP;
    const float right = ui->corner.w > 0.0f ? ui->corner.x - UI_GAP : ui->safe.x + ui->safe.w - margin;

    // The bar is one row on every screen; only tabs that do not fit it stand beneath.
    UiScaffold at = {.tabs_beneath = tabs != NULL && tabs->least_w > right - left};
    const float across = ui->safe.w - 2.0f * margin;
    const float back_bottom = back.y + control_h;
    const float corner_bottom = ui->corner.h > 0.0f ? ui->corner.y + ui->corner.h : back_bottom;
    const float bar_bottom = back_bottom > corner_bottom ? back_bottom : corner_bottom;
    float top = bar_bottom + UI_GAP;
    if (at.tabs_beneath) {
        at.heading = (UiRect){ui->safe.x + margin, bar_bottom + 0.75f * UI_GAP, across, tabs->beneath_h};
        top = at.heading.y + tabs->beneath_h + UI_GAP;
    }
    const UiRect room = {ui->safe.x + margin, top, across, ui->safe.y + ui->safe.h - margin - top};

    const float dock_h = ui_grid_height(needs->dock_rows, 1, control_h, UI_GAP);
    const UiCut docked = needs->dock_rows > 0 ? ui_cut_bottom(room, dock_h, UI_GAP) : (UiCut){{0}, room};
    const float dock_w = UI_WAY_ON_WIDTH + (needs->beside_w > 0.0f ? UI_GAP + needs->beside_w : 0.0f);
    const float bar_taken = at.tabs_beneath ? 0.0f : (tabs != NULL ? tabs->least_w : TITLE_LEAST) + UI_GAP;
    at.dock_in_bar = needs->dock_rows == 1 && docked.rest.h < needs->body_h && bar_taken + dock_w <= right - left;

    UiRect body = at.dock_in_bar ? room : docked.rest;
    if (needs->most_w > 0.0f && needs->most_w < across) {
        body.x += 0.5f * (across - needs->most_w);
        body.w = needs->most_w;
    }
    if (needs->dock_rows > 0) {
        at.way_on =
            at.dock_in_bar ? (UiRect){right - UI_WAY_ON_WIDTH, back.y, UI_WAY_ON_WIDTH, control_h} : ui_way_on_rect(ui);
        const float row_x = at.dock_in_bar ? right - dock_w : room.x;
        at.beside = (UiRect){row_x, at.way_on.y, at.way_on.x - UI_GAP - row_x, control_h};
        if (needs->dock_rows == 2) at.upper = ui_cut_top(docked.strip, control_h, UI_GAP).strip;
    }
    if (needs->dock_rows > 0 && needs->beside_w <= 0.0f) {
        if (!at.dock_in_bar) {
            // Beside the way on, from under the body's left edge.
            at.hint = (UiRect){body.x, at.beside.y, at.way_on.x - UI_GAP - body.x, control_h};
        } else if (body.h - needs->body_h >= HINT_LINE + 0.5f * UI_GAP) {
            const UiCut spare = ui_cut_bottom(body, HINT_LINE, 0.5f * UI_GAP);
            at.hint = spare.strip;
            body = spare.rest;
        }
    }
    at.body = body;
    const float bar_right = at.dock_in_bar ? right - dock_w - UI_GAP : right;
    if (!at.tabs_beneath) at.heading = (UiRect){left, back.y, bar_right - left, control_h};
    return at;
}
