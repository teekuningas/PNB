#include "clubs_menu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "fill_player_data.h"
#include "font.h"
#include "i18n.h"
#include "kit_atlas.h"
#include "log.h"
#include "menu_helpers.h"
#include "platform.h"
#include "rng.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define CLUBS_WIDE_LEAST 1120.0f
#define CLUBS_KIT_WIDE_LEAST 720.0f
#define CLUBS_KIT_NAME_ROW_LEAST 860.0f
#define CLUBS_PAD 14.0f

// Roster tab: each player row offers its name, two `- n +` steppers (Speed, Power), and Up/Down reorder buttons.
enum {
    ROSTER_COL_NAME = 0,
    ROSTER_COL_SPEED_DEC,
    ROSTER_COL_SPEED_INC,
    ROSTER_COL_POWER_DEC,
    ROSTER_COL_POWER_INC,
    ROSTER_COL_UP,
    ROSTER_COL_DOWN,
    ROSTER_COLS = 7,
    ROSTER_ROWS = PLAYERS_IN_TEAM + JOKER_COUNT,
};

// The editor's focus table: club list & list-dock actions, then the tab strip, then all workspace controls in one
// contiguous range [CLUBS_FOCUS_NAME..CLUBS_FOCUS_COUNT) so ui_scroll_pane_move_focus walks both Kit and Roster tabs.
enum {
    CLUBS_FOCUS_LIST = 0,
    CLUBS_FOCUS_EXPORT,
    CLUBS_FOCUS_IMPORT,
    CLUBS_FOCUS_RESET,
    CLUBS_FOCUS_RETRY,
    CLUBS_FOCUS_TABS, // the tab strip: one control, whose choice is the tab shown
    CLUBS_FOCUS_NAME,
    CLUBS_FOCUS_COPY,
    CLUBS_FOCUS_DELETE,
    CLUBS_FOCUS_KIT, // home and away previews also select the kit being edited
    CLUBS_FOCUS_PATTERN = CLUBS_FOCUS_KIT + 2, // four patterns
    CLUBS_FOCUS_PANTS_STRIPE = CLUBS_FOCUS_PATTERN + 4,
    CLUBS_FOCUS_RANDOM_COLORS,
    CLUBS_FOCUS_PART, // six kit parts
    CLUBS_FOCUS_SWATCH = CLUBS_FOCUS_PART + 6,
    CLUBS_FOCUS_ROSTER = CLUBS_FOCUS_SWATCH + CLUBS_PALETTE_COUNT,
    CLUBS_FOCUS_COUNT = CLUBS_FOCUS_ROSTER + ROSTER_ROWS * ROSTER_COLS,
};

static const KitColor CLUBS_PALETTE[CLUBS_PALETTE_COUNT] = {
    {248, 248, 248}, // Crisp White
    {198, 204, 212}, // Silver
    {62, 68, 76}, // Slate Charcoal
    {26, 26, 30}, // Jet Black
    {212, 28, 44}, // Crimson Red
    {136, 18, 36}, // Burgundy
    {232, 100, 20}, // Vibrant Orange
    {240, 196, 25}, // Bright Gold
    {240, 226, 34}, // Meadow Yellow
    {97, 64, 10}, // Chestnut Brown
    {21, 120, 60}, // Forest Green
    {28, 154, 126}, // Emerald Teal
    {24, 136, 184}, // Sky Teal
    {29, 98, 216}, // Cobalt Blue
    {22, 72, 154}, // Royal Blue
    {18, 38, 84}, // Deep Navy
    {91, 0, 143}, // Deep Purple
    {196, 46, 132}, // Magenta Rose
};

static int clubs_is_wide(const UiFrame* ui)
{
    return (ui->safe.w - 2.0f * ui_margin(ui)) >= CLUBS_WIDE_LEAST;
}

static float clubs_min_btn_width(const UiMetrics* m, const char* const* labels, int count, float extra)
{
    const UiTextSize sz = ui_text(m, UI_TEXT_LABEL);
    const float min_font = sz.least > 0.78f * sz.units ? sz.least : 0.78f * sz.units;
    float w = ui_labels_least_width(
        get_font_atlas(), labels, count, (UiTextSize){sz.units, min_font}, UI_BUTTON_TEXT_INSET + extra
    );
    const float floor_w = ui_control_height(m);
    return w < floor_w ? floor_w : w;
}

static void shift_rect_y(UiRect* r, float dy)
{
    r->y += dy;
}

static void layout_kit_workspace(ClubsLayout* layout, const UiMetrics* m, Language lang)
{
    const float control_h = ui_control_height(m);
    const float cap_h = ui_text(m, UI_TEXT_CAPTION).units;
    const UiRect vp = layout->workspace_viewport;

    const char* copy_lbl = i18n_get(lang, STR_CLUBS_COPY);
    const char* del_lbls[2] = {i18n_get(lang, STR_CLUBS_DELETE), i18n_get(lang, STR_CLUBS_CONFIRM_DELETE)};
    const char* pat_lbls[4] = {
        i18n_get(lang, STR_CLUBS_PAT_SOLID),
        i18n_get(lang, STR_CLUBS_PAT_PINSTRIPE),
        i18n_get(lang, STR_CLUBS_PAT_HOOPS),
        i18n_get(lang, STR_CLUBS_PAT_WIDE),
    };
    const char* toggle_lbls[2] = {i18n_get(lang, STR_CLUBS_PANTS_STRIPE), i18n_get(lang, STR_CLUBS_RANDOM_COLORS)};
    const char* part_lbls[6] = {
        i18n_get(lang, STR_CLUBS_PART_JERSEY),  i18n_get(lang, STR_CLUBS_PART_STRIPE),
        i18n_get(lang, STR_CLUBS_PART_SLEEVES), i18n_get(lang, STR_CLUBS_PART_PANTS),
        i18n_get(lang, STR_CLUBS_PART_PANEL),   i18n_get(lang, STR_CLUBS_PART_HELMET),
    };

    const float copy_min = clubs_min_btn_width(m, &copy_lbl, 1, 0.0f);
    const float del_min = clubs_min_btn_width(m, del_lbls, 2, 0.0f);
    const float pat_min = clubs_min_btn_width(m, pat_lbls, 4, 0.0f);
    const float toggle_min = clubs_min_btn_width(m, toggle_lbls, 2, 0.0f);
    const float part_min = clubs_min_btn_width(m, part_lbls, 6, 26.0f); // extra for color dot
    const float gap = 8.0f;

    for (int pass = 0; pass < 2; pass++) {
        const float sb = (pass == 1) ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
        const float avail_w = vp.w - sb;
        layout->work_wide = (avail_w >= CLUBS_KIT_WIDE_LEAST) ? 1 : 0;
        const float x0 = vp.x;
        float y = vp.y;

        if (layout->work_wide) {
            // Top bar inside workspace: Name label, then Name box (+ Copy + Delete beside it when measured widths fit).
            layout->kit_name_label = (UiRect){x0, y, avail_w, cap_h + 4.0f};
            y += cap_h + 8.0f;
            const float cw = copy_min > 180.0f ? copy_min : 180.0f;
            const float dw = del_min > 180.0f ? del_min : 180.0f;
            const float name_row_min = cw + dw + 260.0f + 20.0f;
            if (avail_w >= CLUBS_KIT_NAME_ROW_LEAST && avail_w >= name_row_min) {
                const UiCut del_cut = ui_cut_right((UiRect){x0, y, avail_w, control_h}, dw, 10.0f);
                const UiCut copy_cut = ui_cut_right(del_cut.rest, cw, 10.0f);
                layout->kit_name = copy_cut.rest;
                layout->kit_copy = copy_cut.strip;
                layout->kit_delete = del_cut.strip;
                y += control_h + 16.0f;
            } else {
                layout->kit_name = (UiRect){x0, y, avail_w, control_h};
                y += control_h + gap;
                const UiRect cd_area = {x0, y, avail_w, control_h};
                layout->kit_copy = ui_grid_cell(cd_area, 2, control_h, gap, gap, 0);
                layout->kit_delete = ui_grid_cell(cd_area, 2, control_h, gap, gap, 1);
                y += control_h + 14.0f;
            }

            // Left controls column + Right Home/Away preview column.
            float prev_w = avail_w * 0.31f;
            if (prev_w < 235.0f) prev_w = 235.0f;
            if (prev_w > 390.0f) prev_w = 390.0f;
            const float left_w = avail_w - prev_w - 18.0f;
            const float body_y = y;

            layout->kit_pattern_label = (UiRect){x0, y, left_w, cap_h + 4.0f};
            y += cap_h + 8.0f;
            const int pat_cols = (4.0f * pat_min + 3.0f * gap <= left_w) ? 4 : 2;
            const float pat_h = ui_grid_height(4, pat_cols, control_h, gap);
            const UiRect pat_area = {x0, y, left_w, pat_h};
            for (int p = 0; p < 4; p++)
                layout->kit_pattern[p] = ui_grid_cell(pat_area, pat_cols, control_h, gap, gap, p);
            y += pat_h + 10.0f;

            const int tog_cols = (2.0f * toggle_min + gap <= left_w) ? 2 : 1;
            const float tog_h = ui_grid_height(2, tog_cols, control_h, gap);
            const UiRect tog_area = {x0, y, left_w, tog_h};
            layout->kit_pants_stripe = ui_grid_cell(tog_area, tog_cols, control_h, gap, gap, 0);
            layout->kit_random_colors = ui_grid_cell(tog_area, tog_cols, control_h, gap, gap, 1);
            y += tog_h + 14.0f;

            const int part_cols = (3.0f * part_min + 2.0f * gap <= left_w) ? 3 : 2;
            const float part_h = ui_grid_height(6, part_cols, control_h, gap);
            const UiRect part_area = {x0, y, left_w, part_h};
            for (int part = 0; part < 6; part++)
                layout->kit_part[part] = ui_grid_cell(part_area, part_cols, control_h, gap, gap, part);
            y += part_h + 14.0f;

            const float sw_h = control_h > 58.0f ? control_h : 58.0f;
            const float sw_grid_h = ui_grid_height(CLUBS_PALETTE_COUNT, 6, sw_h, gap);
            const UiRect sw_area = {x0, y, left_w, sw_grid_h};
            for (int c = 0; c < CLUBS_PALETTE_COUNT; c++)
                layout->kit_swatch[c] = ui_grid_cell(sw_area, 6, sw_h, gap, gap, c);
            y += sw_grid_h;

            const float left_h = y - body_y;
            const float prev_h = left_h > 480.0f ? left_h : 480.0f;
            layout->kit_preview_panel = (UiRect){x0 + left_w + 18.0f, body_y, prev_w, prev_h};
            const UiRect prev_in = ui_inset(layout->kit_preview_panel, 10.0f);
            const float clash_h = cap_h + 8.0f;
            const float card_h = 0.5f * (prev_in.h - clash_h - 14.0f);
            layout->kit_choice[0] = (UiRect){prev_in.x, prev_in.y, prev_in.w, card_h};
            layout->kit_choice[1] = (UiRect){prev_in.x, prev_in.y + card_h + 10.0f, prev_in.w, card_h};
            layout->kit_clash = (UiRect){prev_in.x, prev_in.y + prev_in.h - clash_h, prev_in.w, clash_h};

            const float total_end = (body_y + prev_h > y) ? (body_y + prev_h) : y;
            layout->work_content_h = total_end - vp.y;
        } else {
            // Narrow: preview first (Home & Away side-by-side), then name + copy/delete, pattern, part, palette.
            const float card_h = 196.0f;
            const float clash_h = cap_h + 8.0f;
            const float prev_h = card_h + clash_h + 24.0f;
            layout->kit_preview_panel = (UiRect){x0, y, avail_w, prev_h};
            const UiRect prev_in = ui_inset(layout->kit_preview_panel, 10.0f);
            const float half_w = 0.5f * (prev_in.w - 10.0f);
            layout->kit_choice[0] = (UiRect){prev_in.x, prev_in.y, half_w, card_h};
            layout->kit_choice[1] = (UiRect){prev_in.x + half_w + 10.0f, prev_in.y, half_w, card_h};
            layout->kit_clash = (UiRect){prev_in.x, prev_in.y + card_h + 6.0f, prev_in.w, clash_h};
            y += prev_h + 12.0f;

            layout->kit_name_label = (UiRect){x0, y, avail_w, cap_h + 4.0f};
            y += cap_h + 6.0f;
            layout->kit_name = (UiRect){x0, y, avail_w, control_h};
            y += control_h + gap;
            const UiRect cd_area = {x0, y, avail_w, control_h};
            layout->kit_copy = ui_grid_cell(cd_area, 2, control_h, gap, gap, 0);
            layout->kit_delete = ui_grid_cell(cd_area, 2, control_h, gap, gap, 1);
            y += control_h + 14.0f;

            layout->kit_pattern_label = (UiRect){x0, y, avail_w, cap_h + 4.0f};
            y += cap_h + 6.0f;
            const int pat_cols = (4.0f * pat_min + 3.0f * gap <= avail_w) ? 4 : 2;
            const float pat_h = ui_grid_height(4, pat_cols, control_h, gap);
            const UiRect pat_area = {x0, y, avail_w, pat_h};
            for (int p = 0; p < 4; p++)
                layout->kit_pattern[p] = ui_grid_cell(pat_area, pat_cols, control_h, gap, gap, p);
            y += pat_h + gap;

            const int tog_cols = (2.0f * toggle_min + gap <= avail_w) ? 2 : 1;
            const float tog_h = ui_grid_height(2, tog_cols, control_h, gap);
            const UiRect tog_area = {x0, y, avail_w, tog_h};
            layout->kit_pants_stripe = ui_grid_cell(tog_area, tog_cols, control_h, gap, gap, 0);
            layout->kit_random_colors = ui_grid_cell(tog_area, tog_cols, control_h, gap, gap, 1);
            y += tog_h + 14.0f;

            const int part_cols = (3.0f * part_min + 2.0f * gap <= avail_w) ? 3 : 2;
            const float part_h = ui_grid_height(6, part_cols, control_h, gap);
            const UiRect part_area = {x0, y, avail_w, part_h};
            for (int part = 0; part < 6; part++)
                layout->kit_part[part] = ui_grid_cell(part_area, part_cols, control_h, gap, gap, part);
            y += part_h + 14.0f;

            const float sw_gap = 6.0f;
            const int sw_cols = (6.0f * m->target_floor + 5.0f * sw_gap <= avail_w) ? 6 : 3;
            const float sw_h = control_h;
            const float sw_grid_h = ui_grid_height(CLUBS_PALETTE_COUNT, sw_cols, sw_h, sw_gap);
            const UiRect sw_area = {x0, y, avail_w, sw_grid_h};
            for (int c = 0; c < CLUBS_PALETTE_COUNT; c++)
                layout->kit_swatch[c] = ui_grid_cell(sw_area, sw_cols, sw_h, sw_gap, sw_gap, c);
            y += sw_grid_h;
            layout->work_content_h = y - vp.y;
        }

        layout->work_scrollbar = ui_scroll_max_offset(layout->work_content_h, vp.h) > 0.0f;
        if (pass == 0 && !layout->work_scrollbar) break;
    }
}

static void layout_roster_workspace(ClubsLayout* layout, int num_players, const UiMetrics* m, Language lang)
{
    const float control_h = ui_control_height(m);
    const float cap_h = ui_text(m, UI_TEXT_CAPTION).units;
    const UiRect vp = layout->workspace_viewport;
    if (num_players < 0) num_players = 0;
    if (num_players > ROSTER_ROWS) num_players = ROSTER_ROWS;

    for (int pass = 0; pass < 2; pass++) {
        const float sb = (pass == 1) ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
        const float avail_w = vp.w - sb;
        const float btn = control_h > 44.0f ? control_h : 44.0f;
        const float val_w = 48.0f;
        const float step_gap = 4.0f;
        const float stepper_w = 2.0f * btn + val_w + 2.0f * step_gap;
        const float move_w = 2.0f * btn + 6.0f;
        const float wide_need = 48.0f + 180.0f + 16.0f + 2.0f * stepper_w + 32.0f + move_w + 16.0f;
        layout->work_wide = (avail_w >= wide_need) ? 1 : 0;
        const float x0 = vp.x;
        float y = vp.y;

        if (layout->work_wide) {
            const float head_h = cap_h + 10.0f;
            layout->roster_header = (UiRect){x0, y, avail_w, head_h};
            y += head_h + 6.0f;

            const float row_h = btn + 8.0f;
            const float row_gap = 6.0f;

            for (int i = 0; i < ROSTER_ROWS; i++) {
                const UiRect r = {x0, y, avail_w, row_h};
                layout->roster_row[i] = r;
                const float by = r.y + 0.5f * (r.h - btn);
                const float right_x = r.x + r.w - 8.0f;
                const float down_x = right_x - btn;
                const float up_x = down_x - 6.0f - btn;
                const float pwr_x = up_x - 16.0f - stepper_w;
                const float spd_x = pwr_x - 16.0f - stepper_w;
                const float name_x = r.x + 48.0f;
                const float name_w = spd_x - 16.0f - name_x;

                layout->roster_name[i] = (UiRect){name_x, by, name_w, btn};
                layout->roster_spd_dec[i] = (UiRect){spd_x, by, btn, btn};
                layout->roster_spd_val[i] = (UiRect){spd_x + btn + step_gap, by, val_w, btn};
                layout->roster_spd_inc[i] = (UiRect){spd_x + btn + val_w + 2.0f * step_gap, by, btn, btn};
                layout->roster_pwr_dec[i] = (UiRect){pwr_x, by, btn, btn};
                layout->roster_pwr_val[i] = (UiRect){pwr_x + btn + step_gap, by, val_w, btn};
                layout->roster_pwr_inc[i] = (UiRect){pwr_x + btn + val_w + 2.0f * step_gap, by, btn, btn};
                layout->roster_up[i] = (UiRect){up_x, by, btn, btn};
                layout->roster_down[i] = (UiRect){down_x, by, btn, btn};
                if (i < num_players) y += row_h + row_gap;
            }
            (void)move_w;
        } else {
            const float head_h = cap_h + 10.0f;
            layout->roster_header = (UiRect){x0, y, avail_w, head_h};
            y += head_h + 6.0f;
            const float btn = control_h;
            const float row_h = 2.0f * btn + 22.0f;
            const float row_gap = 10.0f;
            const float step_gap = 4.0f;

            for (int i = 0; i < ROSTER_ROWS; i++) {
                const UiRect r = {x0, y, avail_w, row_h};
                layout->roster_row[i] = r;
                const UiRect in = ui_inset(r, 8.0f);
                const float top_y = in.y;
                const float bot_y = in.y + btn + 6.0f;

                const float down_x = in.x + in.w - btn;
                const float up_x = down_x - 6.0f - btn;
                const float name_x = in.x + 36.0f;
                const float name_w = up_x - 8.0f - name_x;
                layout->roster_name[i] = (UiRect){name_x, top_y, name_w, btn};
                layout->roster_up[i] = (UiRect){up_x, top_y, btn, btn};
                layout->roster_down[i] = (UiRect){down_x, top_y, btn, btn};

                const float half_w = 0.5f * (in.w - 10.0f);
                const float val_w = half_w - 2.0f * btn - 2.0f * step_gap;
                const float spd_x = in.x;
                const float pwr_x = in.x + half_w + 10.0f;
                layout->roster_spd_dec[i] = (UiRect){spd_x, bot_y, btn, btn};
                layout->roster_spd_val[i] = (UiRect){spd_x + btn + step_gap, bot_y, val_w, btn};
                layout->roster_spd_inc[i] = (UiRect){spd_x + half_w - btn, bot_y, btn, btn};
                layout->roster_pwr_dec[i] = (UiRect){pwr_x, bot_y, btn, btn};
                layout->roster_pwr_val[i] = (UiRect){pwr_x + btn + step_gap, bot_y, val_w, btn};
                layout->roster_pwr_inc[i] = (UiRect){pwr_x + half_w - btn, bot_y, btn, btn};
                if (i < num_players) y += row_h + row_gap;
            }
        }

        // Footer note about roster names at bottom of the scroll content.
        TextLine lines[8];
        const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
        const int nlines = text_layout_wrap(
            get_font_atlas(), i18n_get(lang, STR_ROSTER_NAMES_NOTE), avail_w - 16.0f, cap_sz.units, lines, 8
        );
        const float note_h = (float)(nlines > 0 ? nlines : 1) * (cap_sz.units * 1.35f) + 8.0f;
        layout->roster_note = (UiRect){x0 + 8.0f, y + 6.0f, avail_w - 16.0f, note_h};
        layout->work_content_h = (layout->roster_note.y + layout->roster_note.h) - vp.y;

        layout->work_scrollbar = ui_scroll_max_offset(layout->work_content_h, vp.h) > 0.0f;
        if (pass == 0 && !layout->work_scrollbar) break;
    }
}

ClubsLayout clubs_layout(const ClubsMenuState* state, int num_teams, int num_players, const UiFrame* ui, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    const float control_h = ui_control_height(m);
    const int wide = clubs_is_wide(ui);
    const int editing = wide || state->narrow_editing;
    const int failed = (state->write_status == WRITE_FAILED);

    const char* tab_labels[2] = {i18n_get(lang, STR_CLUBS_TAB_KIT), i18n_get(lang, STR_CLUBS_TAB_ROSTER)};
    const UiTabs tabs = ui_tabs(ui, get_font_atlas(), tab_labels, 2);

    const int dock_rows = (!wide && editing) ? (failed ? 1 : 0) : (failed && !wide ? 2 : 1);
    const UiScaffoldNeeds needs = {
        .tabs = (!wide && editing) ? &tabs : NULL,
        .dock_rows = dock_rows,
        .beside_w = (dock_rows > 0) ? UI_LESSER_WIDTH : 0.0f,
    };
    ClubsLayout layout = {.at = ui_scaffold(ui, &needs), .wide = wide, .editing = editing};

    // Dock buttons (Export, Import, Reset on list dock; Retry when a save failed).
    if (!editing || wide) {
        const UiRect row = {
            layout.at.beside.x,
            layout.at.way_on.y,
            (layout.at.way_on.x + layout.at.way_on.w) - layout.at.beside.x,
            control_h,
        };
        const char* exp_lbl = i18n_get(lang, STR_CLUBS_EXPORT);
        const char* imp_lbl = i18n_get(lang, STR_CLUBS_IMPORT);
        const char* rst_lbls[2] = {i18n_get(lang, STR_CLUBS_RESET_EDITS), i18n_get(lang, STR_CLUBS_CONFIRM_RESET)};
        const char* rty_lbl = i18n_get(lang, STR_CLUBS_RETRY_SAVE);
        float ew = clubs_min_btn_width(m, &exp_lbl, 1, 0.0f);
        float iw = clubs_min_btn_width(m, &imp_lbl, 1, 0.0f);
        float rw = clubs_min_btn_width(m, rst_lbls, 2, 0.0f);
        if (ew < 120.0f) ew = 120.0f;
        if (iw < 120.0f) iw = 120.0f;
        if (rw < 200.0f) rw = 200.0f;
        const float dgap = 10.0f;
        if (wide) {
            if (ew > 180.0f) ew = 180.0f;
            if (iw > 180.0f) iw = 180.0f;
            if (rw > 320.0f) rw = 320.0f;
            layout.btn_export = (UiRect){row.x, row.y, ew, control_h};
            layout.btn_import = (UiRect){row.x + ew + dgap, row.y, iw, control_h};
            layout.btn_reset = (UiRect){row.x + row.w - rw, row.y, rw, control_h};
            if (failed) {
                float retry_w = clubs_min_btn_width(m, &rty_lbl, 1, 0.0f);
                if (retry_w < 180.0f) retry_w = 180.0f;
                layout.btn_retry = (UiRect){layout.btn_reset.x - dgap - retry_w, row.y, retry_w, control_h};
            }
        } else {
            // Narrow Step 1: share the full dock width cleanly among Export, Import, Reset.
            const float sum = ew + iw + rw;
            const float avail = row.w - 2.0f * dgap;
            if (sum > avail && sum > 0.0f) {
                ew = avail * (ew / sum);
                iw = avail * (iw / sum);
                rw = avail - ew - iw;
            } else if (avail > sum) {
                const float extra = (avail - sum) / 3.0f;
                ew += extra;
                iw += extra;
                rw += extra;
            }
            layout.btn_export = (UiRect){row.x, row.y, ew, control_h};
            layout.btn_import = (UiRect){row.x + ew + dgap, row.y, iw, control_h};
            layout.btn_reset = (UiRect){row.x + ew + iw + 2.0f * dgap, row.y, rw, control_h};
            if (failed) {
                layout.btn_retry = layout.at.upper;
            }
        }
    } else if (failed) {
        layout.btn_retry = layout.at.way_on;
    }

    const float row_h = ui_row_height(m);
    if (!wide && !editing) {
        layout.left_panel = layout.at.body;
        layout.club_list = (UiScrollListSpec){
            .viewport = ui_inset(layout.left_panel, CLUBS_PAD),
            .item_count = num_teams,
            .row_height = row_h,
            .row_gap = UI_ROW_GAP,
            .scrollbar_w = UI_SCROLLBAR_WIDTH,
        };
        return layout;
    }

    if (wide) {
        float left_w = 0.28f * layout.at.body.w;
        if (left_w < 340.0f) left_w = 340.0f;
        if (left_w > 480.0f) left_w = 480.0f;
        const UiCut split = ui_cut_left(layout.at.body, left_w, UI_GAP);
        layout.left_panel = split.strip;
        layout.club_list = (UiScrollListSpec){
            .viewport = ui_inset(layout.left_panel, CLUBS_PAD),
            .item_count = num_teams,
            .row_height = row_h,
            .row_gap = UI_ROW_GAP,
            .scrollbar_w = UI_SCROLLBAR_WIDTH,
        };

        const UiCut tcut = ui_cut_top(split.rest, control_h, 10.0f);
        layout.tabs = (UiTabStripSpec){.bounds = tcut.strip, .count = 2, .gap = 12.0f, .columns = 0};
        layout.workspace_panel = tcut.rest;
    } else {
        layout.tabs = ui_tabs_spec(&tabs, &layout.at);
        layout.workspace_panel = layout.at.body;
    }
    layout.workspace_viewport = ui_inset(layout.workspace_panel, CLUBS_PAD);

    if (state->active_tab == 0) {
        layout_kit_workspace(&layout, m, lang);
        if (layout.work_scrollbar && state->work_scroll.scroll_y > 0.0f) {
            const float dy = -state->work_scroll.scroll_y;
            shift_rect_y(&layout.kit_name_label, dy);
            shift_rect_y(&layout.kit_name, dy);
            shift_rect_y(&layout.kit_copy, dy);
            shift_rect_y(&layout.kit_delete, dy);
            shift_rect_y(&layout.kit_preview_panel, dy);
            shift_rect_y(&layout.kit_choice[0], dy);
            shift_rect_y(&layout.kit_choice[1], dy);
            shift_rect_y(&layout.kit_clash, dy);
            shift_rect_y(&layout.kit_pattern_label, dy);
            for (int p = 0; p < 4; p++)
                shift_rect_y(&layout.kit_pattern[p], dy);
            shift_rect_y(&layout.kit_pants_stripe, dy);
            shift_rect_y(&layout.kit_random_colors, dy);
            for (int p = 0; p < 6; p++)
                shift_rect_y(&layout.kit_part[p], dy);
            for (int c = 0; c < CLUBS_PALETTE_COUNT; c++)
                shift_rect_y(&layout.kit_swatch[c], dy);
        }
    } else {
        layout_roster_workspace(&layout, num_players, m, lang);
        if (layout.work_scrollbar && state->work_scroll.scroll_y > 0.0f) {
            const float dy = -state->work_scroll.scroll_y;
            shift_rect_y(&layout.roster_header, dy);
            for (int i = 0; i < ROSTER_ROWS; i++) {
                shift_rect_y(&layout.roster_row[i], dy);
                shift_rect_y(&layout.roster_name[i], dy);
                shift_rect_y(&layout.roster_spd_dec[i], dy);
                shift_rect_y(&layout.roster_spd_val[i], dy);
                shift_rect_y(&layout.roster_spd_inc[i], dy);
                shift_rect_y(&layout.roster_pwr_dec[i], dy);
                shift_rect_y(&layout.roster_pwr_val[i], dy);
                shift_rect_y(&layout.roster_pwr_inc[i], dy);
                shift_rect_y(&layout.roster_up[i], dy);
                shift_rect_y(&layout.roster_down[i], dy);
            }
            shift_rect_y(&layout.roster_note, dy);
        }
    }
    return layout;
}

ClubsImportLayout clubs_import_layout(int count, const UiFrame* ui)
{
    const UiMetrics* m = &ui->metrics;
    const UiRect safe = ui->safe;
    const float margin = ui_margin(ui);
    const float control_h = ui_control_height(m);
    const float pad = 20.0f;
    float mw = safe.w - 2.0f * margin;
    if (mw > 960.0f) mw = 960.0f;
    float top = safe.y + margin;
    if (ui->corner.w > 0.0f && safe.x + 0.5f * (safe.w + mw) > ui->corner.x - UI_GAP) {
        const float below_corner = ui->corner.y + ui->corner.h + UI_GAP;
        if (below_corner > top) top = below_corner;
    }
    const float avail_h = (safe.y + safe.h - margin) - top;
    float mh = avail_h > 700.0f ? 700.0f : avail_h;
    const UiRect room = {safe.x + 0.5f * (safe.w - mw), top, mw, avail_h};
    const UiRect modal = ui_rest(room, mh);
    const UiRect inner = ui_inset(modal, pad);

    const float head_h = ui_text(m, UI_TEXT_HEADING).units + 6.0f;
    const float folder_h = ui_text(m, UI_TEXT_CAPTION).units + 6.0f;
    const UiCut c1 = ui_cut_top(inner, head_h, 6.0f);
    const UiCut c2 = ui_cut_top(c1.rest, folder_h, 12.0f);
    const UiCut c3 = ui_cut_bottom(c2.rest, control_h, 14.0f);

    const UiRect btn_row = c3.strip;
    const float gap = 10.0f;
    ClubsImportLayout out = {
        .modal = modal,
        .title = c1.strip,
        .folder = c2.strip,
        .list =
            {
                .viewport = c3.rest,
                .item_count = count,
                .row_height = ui_row_height(m),
                .row_gap = UI_ROW_GAP,
                .scrollbar_w = UI_SCROLLBAR_WIDTH,
            },
        .btn_import = ui_grid_cell(btn_row, 3, control_h, gap, gap, 0),
        .btn_refresh = ui_grid_cell(btn_row, 3, control_h, gap, gap, 1),
        .btn_close = ui_grid_cell(btn_row, 3, control_h, gap, gap, 2),
    };
    return out;
}

static KitColor* kit_part_ptr(TeamKit* kit, int part)
{
    switch (part) {
    case 0:
        return &kit->jersey;
    case 1:
        return &kit->jersey_stripe;
    case 2:
        return &kit->sleeves;
    case 3:
        return &kit->pants;
    case 4:
        return &kit->pants_panel;
    default:
        return &kit->helmet;
    }
}

static KitColor kit_part_value(const TeamKit* kit, int part)
{
    switch (part) {
    case 0:
        return kit->jersey;
    case 1:
        return kit->jersey_stripe;
    case 2:
        return kit->sleeves;
    case 3:
        return kit->pants;
    case 4:
        return kit->pants_panel;
    default:
        return kit->helmet;
    }
}

static int note_club_path(const char* club_id, char dir[PATH_MAX], ClubsMenuState* state)
{
    state->resetting = 0;
    state->saved_flash = 90;
    state->write_status = WRITE_FAILED;
    state->last_saved_path[0] = '\0';
    if (platform_get_profile_clubs_dir(dir, PATH_MAX) != 0) return 1;
    return platform_record_path(state->last_saved_path, sizeof(state->last_saved_path), dir, club_id);
}

static void persist_club(const TeamData* club, int club_index, ClubsMenuState* state)
{
    char dir[PATH_MAX];
    state->pending_club_index = club_index;
    state->deleted_club_id[0] = '\0';
    if (note_club_path(club ? club->id : NULL, dir, state) != 0) return;
    state->write_status = platform_write_record(dir, club->id, club_write_record, club);
}

static void persist_club_delete(const char* club_id, ClubsMenuState* state)
{
    char dir[PATH_MAX];
    state->pending_club_index = -1;
    snprintf(state->deleted_club_id, sizeof(state->deleted_club_id), "%s", club_id ? club_id : "");
    if (note_club_path(club_id, dir, state) != 0) return;
    if (team_catalog_is_stock_id("data/teams.xml", club_id)) {
        state->write_status = platform_write_record(dir, club_id, club_write_tombstone, club_id);
    } else {
        state->write_status = platform_commit_file(state->last_saved_path, NULL);
    }
}

static void finish_catalog_reset(ClubsMenuState* state, TeamCatalog* catalog)
{
    if (fill_player_data(catalog, "data/teams.xml") != 0) {
        state->write_status = WRITE_FAILED;
        return;
    }
    state->resetting = 0;
    state->selected_club = 0;
    state->narrow_editing = 0;
    state->focus = CLUBS_FOCUS_LIST;
    memset(&state->club_scroll, 0, sizeof(state->club_scroll));
    memset(&state->work_scroll, 0, sizeof(state->work_scroll));
}

static void reset_catalog(ClubsMenuState* state, TeamCatalog* catalog)
{
    char dir[PATH_MAX];
    state->resetting = 1;
    state->pending_club_index = -1;
    state->deleted_club_id[0] = '\0';
    state->saved_flash = 90;
    state->last_saved_path[0] = '\0';
    state->write_status = WRITE_COMPLETE;
    if (platform_get_profile_clubs_dir(dir, sizeof(dir)) != 0) {
        state->write_status = WRITE_FAILED;
        return;
    }
    char names[MAX_LOADED_TEAMS * 2][256];
    const int n = platform_list_dir_xml_files(dir, names, MAX_LOADED_TEAMS * 2);
    for (int i = 0; i < n; i++) {
        char path[PATH_MAX];
        int written = snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        if (written < 0 || (size_t)written >= sizeof(path)) continue;
        FileWriteStatus st = platform_commit_file(path, NULL);
        if (st == WRITE_FAILED) {
            state->write_status = WRITE_FAILED;
        } else if (st == WRITE_PENDING && state->write_status != WRITE_FAILED) {
            state->write_status = WRITE_PENDING;
            snprintf(state->last_saved_path, sizeof(state->last_saved_path), "%s", path);
        }
    }
    if (state->write_status == WRITE_COMPLETE) finish_catalog_reset(state, catalog);
}

static void clubs_set_status(ClubsMenuState* state, StringId id, const char* arg)
{
    state->status_id = id;
    if (arg) {
        size_t len = strlen(arg);
        if (len >= sizeof(state->status_arg)) len = sizeof(state->status_arg) - 1u;
        memcpy(state->status_arg, arg, len);
        state->status_arg[len] = '\0';
    } else {
        state->status_arg[0] = '\0';
    }
    state->status_flash = 240;
}

static void format_club_export_filename(const TeamData* club, char* out, size_t out_size)
{
    const char* src = (club->name && club->name[0] != '\0') ? club->name : club->id;
    size_t out_i = 0;
    int last_dash = 1;
    if (src != NULL) {
        for (size_t i = 0; src[i] != '\0' && out_i + 5u < out_size;) {
            const unsigned char c = (unsigned char)src[i];
            char mapped = '\0';
            if (c == 0xC3u && src[i + 1] != '\0') {
                const unsigned char n = (unsigned char)src[i + 1];
                if (n == 0xA4u || n == 0x84u || n == 0xA5u || n == 0x85u)
                    mapped = 'a';
                else if (n == 0xB6u || n == 0x96u)
                    mapped = 'o';
                i += 2;
            } else {
                if (isalnum(c)) {
                    mapped = (char)tolower(c);
                } else if (c == ' ' || c == '-' || c == '_') {
                    mapped = '-';
                }
                i++;
            }
            if (mapped == '-') {
                if (!last_dash) {
                    out[out_i++] = '-';
                    last_dash = 1;
                }
            } else if (mapped != '\0') {
                out[out_i++] = mapped;
                last_dash = 0;
            }
        }
    }
    while (out_i > 0u && out[out_i - 1u] == '-')
        out_i--;
    if (out_i == 0u && club->id != NULL) {
        for (size_t i = 0; club->id[i] != '\0' && out_i + 5u < out_size; i++) {
            const unsigned char c = (unsigned char)club->id[i];
            if (isalnum(c) || c == '_' || c == '-') out[out_i++] = (char)c;
        }
    }
    if (out_i == 0u) {
        snprintf(out, out_size, "club.xml");
    } else {
        snprintf(out + out_i, out_size - out_i, ".xml");
    }
}

static void export_selected_club(ClubsMenuState* state, const TeamData* club)
{
    if (!club || !club->id) return;
    char dir[PATH_MAX], tmp_path[PATH_MAX];
    if (platform_get_profile_clubs_dir(dir, sizeof(dir)) != 0 || platform_ensure_dir(dir) != 0) {
        clubs_set_status(state, STR_SAVE_FAILED, NULL);
        return;
    }
    int written = snprintf(tmp_path, sizeof(tmp_path), "%s/.export_tmp.xml", dir);
    if (written < 0 || (size_t)written >= sizeof(tmp_path) || club_save_file(club, tmp_path) != 0) {
        remove(tmp_path);
        clubs_set_status(state, STR_SAVE_FAILED, NULL);
        return;
    }

    FILE* fp = fopen(tmp_path, "rb");
    if (!fp) {
        remove(tmp_path);
        clubs_set_status(state, STR_SAVE_FAILED, NULL);
        return;
    }
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char* buf = (fsize > 0 && fsize <= 65536) ? (char*)malloc((size_t)fsize + 1u) : NULL;
    size_t nread = buf ? fread(buf, 1, (size_t)fsize, fp) : 0u;
    fclose(fp);
    remove(tmp_path);
    if (!buf || nread != (size_t)fsize) {
        free(buf);
        clubs_set_status(state, STR_SAVE_FAILED, NULL);
        return;
    }
    buf[nread] = '\0';

    char filename[64];
    format_club_export_filename(club, filename, sizeof(filename));

    char exported_path[PATH_MAX];
    int rc = platform_export_file(filename, buf, nread, exported_path, sizeof(exported_path));
    free(buf);
    if (rc == 0) {
        char shown[PATH_MAX];
        platform_path_for_people(exported_path, shown, sizeof(shown));
        clubs_set_status(state, STR_CLUBS_EXPORTED_FMT, shown);
    } else {
        clubs_set_status(state, STR_SAVE_FAILED, NULL);
    }
}

static void select_club(ClubsMenuState* state, int club_index)
{
    state->selected_club = club_index;
    state->confirm_delete = 0;
    state->confirm_reset = 0;
    memset(&state->work_scroll, 0, sizeof(state->work_scroll));
}

static int
apply_imported_club(ClubsMenuState* state, TeamCatalog* catalog, TeamData* incoming, const UiFrame* ui, Language lang)
{
    const int idx = team_catalog_upsert(catalog, incoming);
    if (idx < 0) {
        team_data_free_single(incoming);
        return -1;
    }
    persist_club(&catalog->teams[idx], idx, state);
    select_club(state, idx);
    const ClubsLayout updated = clubs_layout(state, catalog->count, catalog->teams[idx].num_players, ui, lang);
    ui_scroll_list_ensure_visible(&state->club_scroll, &updated.club_list, idx);
    clubs_set_status(state, STR_CLUBS_IMPORTED_FMT, catalog->teams[idx].name);
    return idx;
}

enum {
    IMPORT_FOCUS_LIST = 0,
    IMPORT_FOCUS_IMPORT,
    IMPORT_FOCUS_REFRESH,
    IMPORT_FOCUS_CLOSE,
    IMPORT_FOCUS_COUNT,
};

static void copy_bounded(char* dst, size_t dst_size, const char* src)
{
    if (dst_size == 0u) return;
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= dst_size) len = dst_size - 1u;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void clubs_import_scan(ClubsMenuState* state)
{
    state->import_count = 0;
    state->import_dir[0] = '\0';
    if (platform_get_export_dir(state->import_dir, sizeof(state->import_dir)) != 0) {
        return;
    }
    platform_ensure_dir(state->import_dir);
    char names[CLUBS_IMPORT_MAX][256];
    const int found = platform_list_dir_xml_files(state->import_dir, names, CLUBS_IMPORT_MAX);
    for (int i = 0; i < found && state->import_count < CLUBS_IMPORT_MAX; i++) {
        char path[PATH_MAX];
        int written = snprintf(path, sizeof(path), "%s/%s", state->import_dir, names[i]);
        if (written < 0 || (size_t)written >= sizeof(path)) continue;
        TeamData preview;
        if (club_load_file(path, &preview) != 0) continue;
        ClubsImportItem* item = &state->import_items[state->import_count++];
        memset(item, 0, sizeof(*item));
        copy_bounded(item->filename, sizeof(item->filename), names[i]);
        copy_bounded(
            item->club_name, sizeof(item->club_name),
            (preview.name && preview.name[0] != '\0') ? preview.name : names[i]
        );
        item->kit = preview.kit;
        team_data_free_single(&preview);
    }
    if (state->import_selected >= state->import_count) state->import_selected = state->import_count - 1;
    if (state->import_selected < 0) state->import_selected = 0;
    memset(&state->import_scroll, 0, sizeof(state->import_scroll));
}

static void clubs_import_selected_file(ClubsMenuState* state, TeamCatalog* catalog, const UiFrame* ui, Language lang)
{
    if (state->import_count <= 0 || state->import_selected < 0 || state->import_selected >= state->import_count) {
        clubs_set_status(state, STR_CLUBS_IMPORT_NONE, NULL);
        return;
    }
    char path[PATH_MAX];
    int written =
        snprintf(path, sizeof(path), "%s/%s", state->import_dir, state->import_items[state->import_selected].filename);
    if (written < 0 || (size_t)written >= sizeof(path)) {
        clubs_set_status(state, STR_CLUBS_IMPORT_FAILED, NULL);
        state->import_open = 0;
        return;
    }
    TeamData incoming;
    if (club_load_file(path, &incoming) == 0 && apply_imported_club(state, catalog, &incoming, ui, lang) >= 0) {
        state->import_open = 0;
    } else {
        clubs_set_status(state, STR_CLUBS_IMPORT_FAILED, NULL);
    }
}

static void import_clubs_action(ClubsMenuState* state)
{
    int rc = platform_request_import_club();
    if (rc == 0) {
        state->awaiting_import = 1;
        return;
    }
    clubs_import_scan(state);
    state->import_open = 1;
    state->import_focus = (state->import_count > 0) ? IMPORT_FOCUS_LIST : IMPORT_FOCUS_REFRESH;
}

static void update_import_modal(
    ClubsMenuState* state, TeamCatalog* catalog, const UiNav* nav, const PointerState* pointer, const UiFrame* ui,
    Language lang
)
{
    if (nav->back) {
        state->import_open = 0;
        return;
    }
    const ClubsImportLayout il = clubs_import_layout(state->import_count, ui);
    if (state->import_count > 0) {
        const UiScrollListResult res = ui_scroll_list_update(&state->import_scroll, &il.list, pointer);
        if (res.took_click) {
            if (res.clicked_index >= 0 && res.clicked_index < state->import_count) {
                state->import_selected = res.clicked_index;
            }
            state->import_focus = IMPORT_FOCUS_LIST;
            return;
        }
    }

    UiFocusItem items[IMPORT_FOCUS_COUNT] = {
        [IMPORT_FOCUS_LIST] = {il.list.viewport, state->import_count > 0},
        [IMPORT_FOCUS_IMPORT] = {il.btn_import, state->import_count > 0},
        [IMPORT_FOCUS_REFRESH] = {il.btn_refresh, 1},
        [IMPORT_FOCUS_CLOSE] = {il.btn_close, 1},
    };
    const int chosen = ui_focus_chosen(items, IMPORT_FOCUS_COUNT, pointer, nav, &state->import_focus);
    if (chosen == IMPORT_FOCUS_LIST || chosen == IMPORT_FOCUS_IMPORT) {
        clubs_import_selected_file(state, catalog, ui, lang);
        return;
    }
    if (chosen == IMPORT_FOCUS_REFRESH) {
        clubs_import_scan(state);
        if (state->import_count > 0) state->import_focus = IMPORT_FOCUS_LIST;
        return;
    }
    if (chosen == IMPORT_FOCUS_CLOSE) {
        state->import_open = 0;
        return;
    }
    if (pointer && pointer->active && pointer->clicked && !ui_rect_contains(il.modal, pointer->x, pointer->y)) {
        state->import_open = 0;
        return;
    }

    const UiDir dir = ui_nav_dir(nav);
    if (state->import_focus == IMPORT_FOCUS_LIST &&
        !(dir == UI_DIR_DOWN && state->import_selected + 1 >= state->import_count) &&
        ui_list_step(&state->import_selected, state->import_count, dir)) {
        ui_scroll_list_ensure_visible(&state->import_scroll, &il.list, state->import_selected);
    } else {
        state->import_focus = ui_focus_neighbor(items, IMPORT_FOCUS_COUNT, state->import_focus, dir);
    }
}

static void commit_text_edit(ClubsMenuState* state, TeamCatalog* catalog)
{
    if (state->editing_target == 0 || !state->edit_changed || !catalog || !catalog->teams || state->selected_club < 0 ||
        state->selected_club >= catalog->count) {
        state->editing_target = 0;
        return;
    }

    char* clean = state->edit_buf;
    while (*clean == ' ')
        clean++;
    size_t len = strlen(clean);
    while (len > 0u && clean[len - 1u] == ' ') {
        clean[--len] = '\0';
    }

    TeamData* club = &catalog->teams[state->selected_club];
    if (len > 0u) {
        if (state->editing_target == 1) {
            if (team_catalog_set_club_name(club, clean) == 0) {
                persist_club(club, state->selected_club, state);
            }
        } else if (state->editing_target == 2 && state->selected_player >= 0 &&
                   state->selected_player < club->num_players) {
            if (team_catalog_set_player_name(&club->players[state->selected_player], clean) == 0) {
                club->is_custom = 1;
                persist_club(club, state->selected_club, state);
            }
        }
    }
    state->editing_target = 0;
}

static void begin_text_edit(ClubsMenuState* state, int target, const char* initial)
{
    state->editing_target = target;
    state->edit_changed = 0;
    utf8_copy_prefix(state->edit_buf, sizeof(state->edit_buf), initial, ROSTER_NAME_MAX_CHARS);
    ui_keyboard_reset(&state->keyboard, state->edit_buf);
    state->confirm_delete = 0;
    state->confirm_reset = 0;
}

static void swap_club_players(TeamData* club, int a, int b)
{
    if (!club || !club->players || a < 0 || b < 0 || a >= club->num_players || b >= club->num_players || a == b) return;
    PlayerData tmp = club->players[a];
    club->players[a] = club->players[b];
    club->players[b] = tmp;
    club->is_custom = 1;
}

void init_clubs_menu(ClubsMenuState* state, int num_teams)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));
    state->pending_club_index = -1;
    state->colors_seed = rng_derive((unsigned int)time(NULL));
    if (num_teams <= 0) state->selected_club = 0;
}

int clubs_menu_is_capturing(const ClubsMenuState* state)
{
    return (state != NULL && state->editing_target != 0) ? 1 : 0;
}

int clubs_menu_has_card(const ClubsMenuState* state)
{
    return (state != NULL && (state->editing_target != 0 || state->import_open)) ? 1 : 0;
}

ScreenResult clubs_menu_back_clicked(ClubsMenuState* state, const UiFrame* ui)
{
    if (!state) return SCREEN_BACK;
    if (state->editing_target != 0) {
        state->editing_target = 0;
        return SCREEN_STAY;
    }
    if (state->import_open) {
        state->import_open = 0;
        return SCREEN_STAY;
    }
    if (ui && !clubs_is_wide(ui) && state->narrow_editing) {
        state->narrow_editing = 0;
        state->focus = CLUBS_FOCUS_LIST;
        state->confirm_delete = 0;
        state->confirm_reset = 0;
        return SCREEN_STAY;
    }
    return SCREEN_BACK;
}

static int roster_focus_id(int row, int col)
{
    return CLUBS_FOCUS_ROSTER + row * ROSTER_COLS + col;
}

static UiRect roster_focus_rect(const ClubsLayout* layout, int row, int col)
{
    switch (col) {
    case ROSTER_COL_NAME:
        return layout->roster_name[row];
    case ROSTER_COL_SPEED_DEC:
        return layout->roster_spd_dec[row];
    case ROSTER_COL_SPEED_INC:
        return layout->roster_spd_inc[row];
    case ROSTER_COL_POWER_DEC:
        return layout->roster_pwr_dec[row];
    case ROSTER_COL_POWER_INC:
        return layout->roster_pwr_inc[row];
    case ROSTER_COL_UP:
        return layout->roster_up[row];
    default:
        return layout->roster_down[row];
    }
}

static int club_player_count(const TeamData* club)
{
    int pcount = club->num_players;
    return (pcount > ROSTER_ROWS) ? ROSTER_ROWS : pcount;
}

static UiFocusItem work_item(const ClubsLayout* layout, UiRect r, int enabled, int focused, int clip_scroll)
{
    if (!enabled) return (UiFocusItem){r, 0};
    return clip_scroll ? ui_scroll_focus_item(layout->workspace_viewport, r, 1, focused) : (UiFocusItem){r, 1};
}

static void clubs_focus_items(
    const ClubsMenuState* state, const ClubsLayout* layout, const TeamData* club, int num_teams, int clip_scroll,
    UiFocusItem items[CLUBS_FOCUS_COUNT]
)
{
    memset(items, 0, sizeof(UiFocusItem) * CLUBS_FOCUS_COUNT);
    const int show_list = layout->wide || !layout->editing;
    const int show_work = layout->editing;
    const int kit = show_work && (state->active_tab == 0);
    const int roster = show_work && (state->active_tab == 1);
    const int pcount = club_player_count(club);

    items[CLUBS_FOCUS_LIST] = (UiFocusItem){layout->club_list.viewport, show_list};
    items[CLUBS_FOCUS_EXPORT] = (UiFocusItem){layout->btn_export, show_list};
    items[CLUBS_FOCUS_IMPORT] = (UiFocusItem){layout->btn_import, show_list};
    items[CLUBS_FOCUS_RESET] = (UiFocusItem){layout->btn_reset, show_list};
    items[CLUBS_FOCUS_RETRY] = (UiFocusItem){layout->btn_retry, state->write_status == WRITE_FAILED};
    items[CLUBS_FOCUS_TABS] = (UiFocusItem){layout->tabs.bounds, show_work};

    items[CLUBS_FOCUS_NAME] = work_item(layout, layout->kit_name, kit, state->focus == CLUBS_FOCUS_NAME, clip_scroll);
    items[CLUBS_FOCUS_COPY] = work_item(
        layout, layout->kit_copy, kit && num_teams < MAX_LOADED_TEAMS, state->focus == CLUBS_FOCUS_COPY, clip_scroll
    );
    items[CLUBS_FOCUS_DELETE] =
        work_item(layout, layout->kit_delete, kit && num_teams > 2, state->focus == CLUBS_FOCUS_DELETE, clip_scroll);
    for (int i = 0; i < 2; i++) {
        const int id = CLUBS_FOCUS_KIT + i;
        items[id] = work_item(layout, layout->kit_choice[i], kit, state->focus == id, clip_scroll);
    }
    for (int p = 0; p < 4; p++) {
        const int id = CLUBS_FOCUS_PATTERN + p;
        items[id] = work_item(layout, layout->kit_pattern[p], kit, state->focus == id, clip_scroll);
    }
    items[CLUBS_FOCUS_PANTS_STRIPE] =
        work_item(layout, layout->kit_pants_stripe, kit, state->focus == CLUBS_FOCUS_PANTS_STRIPE, clip_scroll);
    items[CLUBS_FOCUS_RANDOM_COLORS] =
        work_item(layout, layout->kit_random_colors, kit, state->focus == CLUBS_FOCUS_RANDOM_COLORS, clip_scroll);
    for (int part = 0; part < 6; part++) {
        const int id = CLUBS_FOCUS_PART + part;
        items[id] = work_item(layout, layout->kit_part[part], kit, state->focus == id, clip_scroll);
    }
    for (int c = 0; c < CLUBS_PALETTE_COUNT; c++) {
        const int id = CLUBS_FOCUS_SWATCH + c;
        items[id] = work_item(layout, layout->kit_swatch[c], kit, state->focus == id, clip_scroll);
    }
    for (int row = 0; row < ROSTER_ROWS; row++) {
        for (int col = 0; col < ROSTER_COLS; col++) {
            int enabled = roster && row < pcount;
            if (col == ROSTER_COL_UP) enabled = enabled && row > 0;
            if (col == ROSTER_COL_DOWN) enabled = enabled && row + 1 < pcount;
            const int id = roster_focus_id(row, col);
            items[id] =
                work_item(layout, roster_focus_rect(layout, row, col), enabled, state->focus == id, clip_scroll);
        }
    }
}

static void randomize_kit_colors(TeamKit* kit, const TeamKit* other, unsigned int* seed)
{
    KitColor choices[CLUBS_PALETTE_COUNT];
    int count = 0;
    for (int i = 0; i < CLUBS_PALETTE_COUNT; i++) {
        const KitColor color = CLUBS_PALETTE[i];
        const TeamKit candidate = {.jersey = color};
        if (!kit_colors_clash(&candidate, other) && memcmp(&color, &kit->jersey, sizeof(color)) != 0) {
            choices[count++] = color;
        }
    }
    if (count == 0) return;

    KitColor base = choices[seeded_rand(seed, count)];
    TeamKit white = {.jersey = CLUBS_PALETTE[0]};
    KitColor trim = kit_colors_clash(&(TeamKit){.jersey = base}, &white) ? CLUBS_PALETTE[3] : white.jersey;
    kit->jersey = kit->pants = kit->helmet = base;
    kit->jersey_stripe = kit->sleeves = kit->pants_panel = kit->collar = trim;
}

static void clubs_activate(ClubsMenuState* state, TeamCatalog* catalog, int id, const UiFrame* ui, Language lang)
{
    TeamData* club = &catalog->teams[state->selected_club];
    TeamKit* kit = state->active_kit == 0 ? &club->kit : &club->alternate_kit;
    if (id != CLUBS_FOCUS_DELETE) state->confirm_delete = 0;
    if (id != CLUBS_FOCUS_RESET) state->confirm_reset = 0;

    if (id == CLUBS_FOCUS_LIST) {
        if (!clubs_is_wide(ui)) state->narrow_editing = 1;
        state->focus = (state->active_tab == 0) ? CLUBS_FOCUS_NAME : roster_focus_id(state->selected_player, 0);
    } else if (id == CLUBS_FOCUS_EXPORT) {
        export_selected_club(state, club);
    } else if (id == CLUBS_FOCUS_IMPORT) {
        import_clubs_action(state);
    } else if (id == CLUBS_FOCUS_COPY) {
        if (catalog->count >= MAX_LOADED_TEAMS) return;
        int added = team_catalog_add_clone(catalog, state->selected_club);
        if (added >= 0) {
            select_club(state, added);
            const ClubsLayout updated =
                clubs_layout(state, catalog->count, catalog->teams[added].num_players, ui, lang);
            ui_scroll_list_ensure_visible(&state->club_scroll, &updated.club_list, added);
            persist_club(&catalog->teams[added], added, state);
            state->focus = CLUBS_FOCUS_NAME;
        } else {
            pnb_log(LOG_WARN, "Clubs: could not copy the selected club");
        }
    } else if (id == CLUBS_FOCUS_DELETE) {
        if (catalog->count <= 2) return;
        if (!state->confirm_delete) {
            state->confirm_delete = 1;
            return;
        }
        char removed_id[RECORD_ID_MAX];
        snprintf(removed_id, sizeof(removed_id), "%s", club->id ? club->id : "");
        if (team_catalog_remove_at(catalog, state->selected_club) == 0) {
            if (state->selected_club >= catalog->count) state->selected_club = catalog->count - 1;
            persist_club_delete(removed_id, state);
            state->narrow_editing = 0;
            state->focus = CLUBS_FOCUS_LIST;
        }
        state->confirm_delete = 0;
    } else if (id == CLUBS_FOCUS_RESET) {
        if (!state->confirm_reset) {
            state->confirm_reset = 1;
            return;
        }
        reset_catalog(state, catalog);
        state->confirm_reset = 0;
    } else if (id == CLUBS_FOCUS_RETRY) {
        if (state->resetting) {
            reset_catalog(state, catalog);
        } else if (state->deleted_club_id[0] != '\0') {
            char retry_id[RECORD_ID_MAX];
            snprintf(retry_id, sizeof(retry_id), "%s", state->deleted_club_id);
            persist_club_delete(retry_id, state);
            state->focus = clubs_is_wide(ui) ? CLUBS_FOCUS_RESET : CLUBS_FOCUS_LIST;
        } else {
            int idx = (state->pending_club_index >= 0 && state->pending_club_index < catalog->count)
                          ? state->pending_club_index
                          : state->selected_club;
            persist_club(&catalog->teams[idx], idx, state);
            state->focus =
                clubs_is_wide(ui) ? CLUBS_FOCUS_RESET : (state->narrow_editing ? CLUBS_FOCUS_TABS : CLUBS_FOCUS_LIST);
        }
    } else if (id == CLUBS_FOCUS_NAME) {
        begin_text_edit(state, 1, club->name);
    } else if (id >= CLUBS_FOCUS_KIT && id < CLUBS_FOCUS_KIT + 2) {
        state->active_kit = id - CLUBS_FOCUS_KIT;
    } else if (id >= CLUBS_FOCUS_PATTERN && id < CLUBS_FOCUS_PATTERN + 4) {
        kit->pattern = (KitPattern)(id - CLUBS_FOCUS_PATTERN);
        club->is_custom = 1;
        persist_club(club, state->selected_club, state);
    } else if (id == CLUBS_FOCUS_PANTS_STRIPE) {
        kit->pants_pinstripe = !kit->pants_pinstripe;
        club->is_custom = 1;
        persist_club(club, state->selected_club, state);
    } else if (id == CLUBS_FOCUS_RANDOM_COLORS) {
        const TeamKit* other = state->active_kit == 0 ? &club->alternate_kit : &club->kit;
        randomize_kit_colors(kit, other, &state->colors_seed);
        club->is_custom = 1;
        persist_club(club, state->selected_club, state);
    } else if (id >= CLUBS_FOCUS_PART && id < CLUBS_FOCUS_PART + 6) {
        state->kit_part = id - CLUBS_FOCUS_PART;
    } else if (id >= CLUBS_FOCUS_SWATCH && id < CLUBS_FOCUS_SWATCH + CLUBS_PALETTE_COUNT) {
        const KitColor color = CLUBS_PALETTE[id - CLUBS_FOCUS_SWATCH];
        *kit_part_ptr(kit, state->kit_part) = color;
        if (state->kit_part == 1) kit->collar = color;
        club->is_custom = 1;
        persist_club(club, state->selected_club, state);
    } else if (id >= CLUBS_FOCUS_ROSTER && id < CLUBS_FOCUS_COUNT) {
        const int row = (id - CLUBS_FOCUS_ROSTER) / ROSTER_COLS;
        const int col = (id - CLUBS_FOCUS_ROSTER) % ROSTER_COLS;
        const int pcount = club_player_count(club);
        if (row >= pcount) return;
        state->selected_player = row;
        if (col == ROSTER_COL_NAME) {
            begin_text_edit(state, 2, club->players[row].name);
            return;
        }
        if (col == ROSTER_COL_UP || col == ROSTER_COL_DOWN) {
            const int to = (col == ROSTER_COL_UP) ? row - 1 : row + 1;
            if (to < 0 || to >= pcount) return;
            swap_club_players(club, row, to);
            state->selected_player = to;
            int follow = col;
            if (to == 0) follow = ROSTER_COL_DOWN;
            if (to + 1 == pcount) follow = ROSTER_COL_UP;
            state->focus = roster_focus_id(to, follow);
        } else if (col == ROSTER_COL_SPEED_DEC) {
            if (club->players[row].speed > 1) {
                club->players[row].speed--;
                club->is_custom = 1;
            }
        } else if (col == ROSTER_COL_SPEED_INC) {
            if (club->players[row].speed < 5) {
                club->players[row].speed++;
                club->is_custom = 1;
            }
        } else if (col == ROSTER_COL_POWER_DEC) {
            if (club->players[row].power > 1) {
                club->players[row].power--;
                club->is_custom = 1;
            }
        } else if (col == ROSTER_COL_POWER_INC) {
            if (club->players[row].power < 5) {
                club->players[row].power++;
                club->is_custom = 1;
            }
        }
        persist_club(club, state->selected_club, state);
    }
}

static void update_text_edit(
    ClubsMenuState* state, TeamCatalog* catalog, const UiNav* nav, const PointerState* pointer, const UiFrame* ui,
    const RawInputState* raw
)
{
    if (nav->back || (raw && raw->cancel_pressed)) {
        state->editing_target = 0;
        return;
    }

    UiKeyboard* kb = &state->keyboard;
    UiNav edit_nav = *nav;
    if (raw) {
        if (raw->text_utf8[0] || raw->backspace_pressed) {
            state->edit_changed |=
                raw_input_edit_text(state->edit_buf, sizeof(state->edit_buf), ROSTER_NAME_MAX_CHARS, raw);
            ui_keyboard_reset(kb, state->edit_buf);
        }
        edit_nav.up |= raw->pressed_key == PHYS_KEY_UP;
        edit_nav.down |= raw->pressed_key == PHYS_KEY_DOWN;
        edit_nav.left |= raw->pressed_key == PHYS_KEY_LEFT;
        edit_nav.right |= raw->pressed_key == PHYS_KEY_RIGHT;
        edit_nav.confirm |= raw->confirm_pressed;
    }

    const UiKeyboardLayout kl = ui_keyboard_layout(ui);
    UiFocusItem keys[UI_KEYBOARD_KEY_COUNT];
    ui_keyboard_focus_items(ui, keys);
    const int pressed = ui_focus_chosen(keys, UI_KEYBOARD_KEY_COUNT, pointer, &edit_nav, &kb->focus);
    if (pressed < 0) {
        if (pointer && pointer->active && pointer->clicked && !ui_rect_contains(kl.panel, pointer->x, pointer->y)) {
            commit_text_edit(state, catalog);
        } else {
            kb->focus = ui_focus_neighbor(keys, UI_KEYBOARD_KEY_COUNT, kb->focus, ui_nav_dir(&edit_nav));
        }
        return;
    }

    RawInputState typed;
    ui_keyboard_press(kb, pressed, &typed);
    if (typed.cancel_pressed) {
        state->editing_target = 0;
    } else if (typed.confirm_pressed) {
        commit_text_edit(state, catalog);
    } else if (raw_input_edit_text(state->edit_buf, sizeof(state->edit_buf), ROSTER_NAME_MAX_CHARS, &typed)) {
        state->edit_changed = 1;
        ui_keyboard_follow_text(kb, state->edit_buf);
    }
}

static ScreenResult clubs_back(ClubsMenuState* state, int wide)
{
    if (state->confirm_delete || state->confirm_reset) {
        state->confirm_delete = 0;
        state->confirm_reset = 0;
        return SCREEN_STAY;
    }
    if (!wide && state->narrow_editing) {
        state->narrow_editing = 0;
        state->focus = CLUBS_FOCUS_LIST;
        return SCREEN_STAY;
    }
    if (state->focus != CLUBS_FOCUS_LIST) {
        state->focus = CLUBS_FOCUS_LIST;
        return SCREEN_STAY;
    }
    return SCREEN_BACK;
}

ScreenResult update_clubs_menu(
    ClubsMenuState* state, TeamCatalog* catalog, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang, const RawInputState* raw
)
{
    if (!state || !catalog || !keyStates) return SCREEN_BACK;
    if (state->write_status == WRITE_PENDING) {
        state->write_status =
            (state->last_saved_path[0] != '\0') ? platform_file_status(state->last_saved_path) : WRITE_FAILED;
        if (state->resetting && state->write_status == WRITE_COMPLETE) {
            char dir[PATH_MAX];
            char remaining[1][256];
            if (platform_get_profile_clubs_dir(dir, sizeof(dir)) == 0 &&
                platform_list_dir_xml_files(dir, remaining, 1) > 0) {
                state->write_status = WRITE_FAILED;
            } else {
                finish_catalog_reset(state, catalog);
            }
        }
        return SCREEN_STAY;
    } else if (state->saved_flash > 0) {
        state->saved_flash--;
    }
    if (state->status_flash > 0) state->status_flash--;

    if (state->awaiting_import) {
        static char picked[65536];
        TeamData incoming;
        const int take = platform_take_imported_club(picked, sizeof(picked));
        if (take > 0) {
            state->awaiting_import = 0;
            if (club_parse_xml_string(picked, &incoming) == 0) {
                apply_imported_club(state, catalog, &incoming, ui, lang);
            } else {
                clubs_set_status(state, STR_CLUBS_IMPORT_FAILED, NULL);
            }
        } else if (take < 0) {
            state->awaiting_import = 0;
        }
    }

    if (catalog->count <= 0 || !catalog->teams) return SCREEN_BACK;
    if (state->selected_club >= catalog->count) state->selected_club = catalog->count - 1;
    if (state->selected_club < 0) state->selected_club = 0;
    if (state->focus < 0 || state->focus >= CLUBS_FOCUS_COUNT) state->focus = CLUBS_FOCUS_LIST;

    const UiNav nav = ui_nav_from_any(keyStates);

    if (state->editing_target != 0) {
        update_text_edit(state, catalog, &nav, pointer, ui, raw);
        return SCREEN_STAY;
    }
    if (state->import_open) {
        update_import_modal(state, catalog, &nav, pointer, ui, lang);
        return SCREEN_STAY;
    }

    const TeamData* club = &catalog->teams[state->selected_club];
    ClubsLayout layout = clubs_layout(state, catalog->count, club->num_players, ui, lang);
    if (nav.back) return clubs_back(state, layout.wide);

    if (layout.editing && layout.work_content_h > 0.0f) {
        const float prev_scroll = state->work_scroll.scroll_y;
        ui_scroll_pane_update(
            &state->work_scroll, layout.workspace_viewport, layout.work_content_h, UI_SCROLLBAR_WIDTH, pointer
        );
        if (state->work_scroll.scroll_y != prev_scroll) {
            layout = clubs_layout(state, catalog->count, club->num_players, ui, lang);
        }
    }

    if (layout.wide || !layout.editing) {
        const UiScrollListResult list_res = ui_scroll_list_update(&state->club_scroll, &layout.club_list, pointer);
        if (list_res.took_click) {
            if (list_res.clicked_index >= 0 && list_res.clicked_index < catalog->count) {
                select_club(state, list_res.clicked_index);
                if (!layout.wide) {
                    state->narrow_editing = 1;
                    state->focus = (state->active_tab == 0) ? CLUBS_FOCUS_NAME : roster_focus_id(0, 0);
                    return SCREEN_STAY;
                }
            }
            state->focus = CLUBS_FOCUS_LIST;
            return SCREEN_STAY;
        }
    }

    if (layout.editing) {
        const int clicked_tab = ui_tab_strip_update(&layout.tabs, pointer);
        if (clicked_tab >= 0) {
            if (state->active_tab != clicked_tab) {
                state->active_tab = clicked_tab;
                memset(&state->work_scroll, 0, sizeof(state->work_scroll));
            }
            state->focus = CLUBS_FOCUS_TABS;
            state->confirm_delete = 0;
            state->confirm_reset = 0;
            return SCREEN_STAY;
        }
    }

    const PointerState* act_ptr = (pointer && (pointer->dragging || state->work_scroll.thumb_drag)) ? NULL : pointer;
    UiFocusItem all_items[CLUBS_FOCUS_COUNT];
    UiFocusItem visible_items[CLUBS_FOCUS_COUNT];
    clubs_focus_items(state, &layout, club, catalog->count, 0, all_items);
    clubs_focus_items(state, &layout, club, catalog->count, 1, visible_items);
    const int chosen = ui_focus_chosen(visible_items, CLUBS_FOCUS_COUNT, act_ptr, &nav, &state->focus);
    if (chosen >= 0) {
        clubs_activate(state, catalog, chosen, ui, lang);
        return SCREEN_STAY;
    }

    const UiDir dir = ui_nav_dir(&nav);
    if (layout.editing && (nav.prev_tab || nav.next_tab)) {
        const int prev = state->active_tab;
        ui_tabs_step(&state->active_tab, 2, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        if (state->active_tab != prev) memset(&state->work_scroll, 0, sizeof(state->work_scroll));
        if (state->focus != CLUBS_FOCUS_LIST) state->focus = CLUBS_FOCUS_TABS;
    } else if (state->focus == CLUBS_FOCUS_LIST &&
               (layout.wide || !(dir == UI_DIR_DOWN && state->selected_club + 1 == catalog->count)) &&
               ui_list_step(&state->selected_club, catalog->count, dir)) {
        select_club(state, state->selected_club);
        ui_scroll_list_ensure_visible(&state->club_scroll, &layout.club_list, state->selected_club);
    } else if (layout.editing && state->focus == CLUBS_FOCUS_TABS &&
               !(layout.at.dock_in_bar && dir == UI_DIR_RIGHT && state->active_tab + 1 >= 2) &&
               ui_tabs_step(&state->active_tab, 2, dir)) {
        memset(&state->work_scroll, 0, sizeof(state->work_scroll));
    } else if (layout.editing) {
        ui_scroll_pane_move_focus(
            &state->work_scroll, layout.workspace_viewport, layout.work_content_h, all_items, visible_items,
            CLUBS_FOCUS_COUNT, CLUBS_FOCUS_NAME, CLUBS_FOCUS_COUNT - CLUBS_FOCUS_NAME, &state->focus, dir
        );
    } else {
        state->focus = ui_focus_neighbor(visible_items, CLUBS_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

static void draw_kit_figure(UiRect area, const TeamKit* kit)
{
    const float cx = area.x + area.w * 0.5f;
    const float scale = area.h / 260.0f;

    UiRect helmet = {cx - 26.0f * scale, area.y + 8.0f * scale, 52.0f * scale, 34.0f * scale};
    render_draw_rect_2d(
        helmet.x, helmet.y, helmet.w, helmet.h, kit->helmet.r / 255.0f, kit->helmet.g / 255.0f, kit->helmet.b / 255.0f,
        1.0f
    );
    ui_draw_border_2d(helmet, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);

    UiRect collar = {cx - 20.0f * scale, area.y + 46.0f * scale, 40.0f * scale, 12.0f * scale};
    render_draw_rect_2d(
        collar.x, collar.y, collar.w, collar.h, kit->collar.r / 255.0f, kit->collar.g / 255.0f, kit->collar.b / 255.0f,
        1.0f
    );
    ui_draw_border_2d(collar, 1.5f, 0.08f, 0.10f, 0.06f, 0.75f);

    UiRect sl = {cx - 88.0f * scale, area.y + 58.0f * scale, 36.0f * scale, 74.0f * scale};
    UiRect sr = {cx + 52.0f * scale, area.y + 58.0f * scale, 36.0f * scale, 74.0f * scale};
    render_draw_rect_2d(
        sl.x, sl.y, sl.w, sl.h, kit->sleeves.r / 255.0f, kit->sleeves.g / 255.0f, kit->sleeves.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        sr.x, sr.y, sr.w, sr.h, kit->sleeves.r / 255.0f, kit->sleeves.g / 255.0f, kit->sleeves.b / 255.0f, 1.0f
    );
    ui_draw_border_2d(sl, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);
    ui_draw_border_2d(sr, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);

    UiRect torso = {cx - 52.0f * scale, area.y + 58.0f * scale, 104.0f * scale, 96.0f * scale};
    render_draw_rect_2d(
        torso.x, torso.y, torso.w, torso.h, kit->jersey.r / 255.0f, kit->jersey.g / 255.0f, kit->jersey.b / 255.0f, 1.0f
    );
    float sr_c = kit->jersey_stripe.r / 255.0f;
    float sg_c = kit->jersey_stripe.g / 255.0f;
    float sb_c = kit->jersey_stripe.b / 255.0f;
    if (kit->pattern == KIT_PATTERN_PINSTRIPE) {
        for (int i = 1; i < 8; i++) {
            float sx = torso.x + torso.w * ((float)i / 8.0f);
            render_draw_rect_2d(sx, torso.y, 2.5f * scale, torso.h, sr_c, sg_c, sb_c, 0.95f);
        }
    } else if (kit->pattern == KIT_PATTERN_HOOPS) {
        for (int i = 0; i < 4; i++) {
            float sy = torso.y + torso.h * ((float)i / 4.0f) + 4.0f * scale;
            render_draw_rect_2d(torso.x, sy, torso.w, 8.0f * scale, sr_c, sg_c, sb_c, 0.95f);
        }
    } else if (kit->pattern == KIT_PATTERN_WIDE_STRIPE) {
        for (int i = 0; i < 3; i++) {
            float sx = torso.x + torso.w * ((float)(i * 2 + 1) / 6.0f);
            render_draw_rect_2d(sx, torso.y, torso.w / 6.0f, torso.h, sr_c, sg_c, sb_c, 0.95f);
        }
    }
    ui_draw_border_2d(torso, 2.0f, 0.08f, 0.10f, 0.06f, 0.88f);

    UiRect pl = {cx - 46.0f * scale, area.y + 158.0f * scale, 42.0f * scale, 92.0f * scale};
    UiRect pr = {cx + 4.0f * scale, area.y + 158.0f * scale, 42.0f * scale, 92.0f * scale};
    render_draw_rect_2d(
        pl.x, pl.y, pl.w, pl.h, kit->pants.r / 255.0f, kit->pants.g / 255.0f, kit->pants.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        pr.x, pr.y, pr.w, pr.h, kit->pants.r / 255.0f, kit->pants.g / 255.0f, kit->pants.b / 255.0f, 1.0f
    );
    float panel_w = 8.0f * scale;
    render_draw_rect_2d(
        pl.x, pl.y, panel_w, pl.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
        kit->pants_panel.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        pr.x + pr.w - panel_w, pr.y, panel_w, pr.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
        kit->pants_panel.b / 255.0f, 1.0f
    );
    if (kit->pants_pinstripe) {
        for (int i = 1; i < 4; i++) {
            float ox = pl.w * ((float)i / 4.0f);
            render_draw_rect_2d(
                pl.x + ox, pl.y, 2.0f * scale, pl.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
                kit->pants_panel.b / 255.0f, 0.90f
            );
            render_draw_rect_2d(
                pr.x + ox, pr.y, 2.0f * scale, pr.h, kit->pants_panel.r / 255.0f, kit->pants_panel.g / 255.0f,
                kit->pants_panel.b / 255.0f, 0.90f
            );
        }
    }
    ui_draw_border_2d(pl, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);
    ui_draw_border_2d(pr, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);
}

static int rect_in_vp(UiRect vp, UiRect r)
{
    return r.y + r.h >= vp.y && r.y <= vp.y + vp.h;
}

static void draw_clubs_kit_tab(
    const ClubsMenuState* state, const ClubsLayout* layout, const TeamData* club, int num_teams, const UiMetrics* m,
    const PointerState* pointer, Language lang
)
{
    const UiRect vp = layout->workspace_viewport;
    const TeamKit* kit = state->active_kit == 0 ? &club->kit : &club->alternate_kit;
    const UiTextSize body_sz = ui_text(m, UI_TEXT_BODY);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);

    // Preview panel (Home / Away)
    if (rect_in_vp(vp, layout->kit_preview_panel)) {
        ui_draw_panel(layout->kit_preview_panel);
        const StringId labels[2] = {STR_CLUBS_PREVIEW_PRIMARY, STR_CLUBS_PREVIEW_ALTERNATE};
        const TeamKit* kits[2] = {&club->kit, &club->alternate_kit};
        for (int i = 0; i < 2; i++) {
            const UiRect r = layout->kit_choice[i];
            const char* lbl = i18n_get(lang, labels[i]);
            const UiButtonResult st = ui_button_interact(r, pointer, 1);
            ui_draw_row_bg(r, lbl, 0, 0, 0, 0, 0);
            const float head_h = cap_sz.units + 14.0f;
            const UiRect hdr = {r.x, r.y, r.w, head_h};
            if (state->active_kit == i) {
                render_draw_rect_2d(hdr.x, hdr.y, hdr.w, hdr.h, 1.0f, 0.91f, 0.42f, 0.94f);
                ui_draw_border_2d(hdr, st.hovered ? 3.0f : 2.5f, 0.08f, 0.11f, 0.05f, st.hovered ? 1.0f : 0.90f);
            } else {
                render_draw_rect_2d(hdr.x, hdr.y, hdr.w, hdr.h, 0.90f, 0.96f, 0.80f, st.hovered ? 0.92f : 0.72f);
                ui_draw_border_2d(hdr, 1.5f, 0.08f, 0.12f, 0.05f, 0.35f);
            }
            ui_draw_words_fitted(
                lbl, hdr.x + 0.5f * hdr.w, hdr.y + 0.5f * hdr.h, hdr.w - 12.0f, cap_sz, 0.0f, 0.0f, 0.0f, 1.0f
            );
            draw_kit_figure((UiRect){r.x, r.y + head_h + 6.0f, r.w, r.h - head_h - 12.0f}, kits[i]);
            if (state->focus == CLUBS_FOCUS_KIT + i) ui_draw_focus_ring(r);
        }
        if (kit_colors_clash(kits[0], kits[1])) {
            ui_draw_words_fitted(
                i18n_get(lang, STR_CLUBS_KIT_CLASH), layout->kit_clash.x + 0.5f * layout->kit_clash.w,
                layout->kit_clash.y + 0.5f * layout->kit_clash.h, layout->kit_clash.w, cap_sz, 0.55f, 0.10f, 0.06f, 1.0f
            );
        }
    }

    // Club name + Copy + Delete
    if (rect_in_vp(vp, layout->kit_name_label)) {
        ui_draw_words_left(
            i18n_get(lang, STR_CLUBS_NAME_LABEL), layout->kit_name_label.x,
            layout->kit_name_label.y + 0.5f * layout->kit_name_label.h, layout->kit_name_label.w, cap_sz, 0
        );
    }
    if (rect_in_vp(vp, layout->kit_name)) {
        const UiRect nb = layout->kit_name;
        ui_audit_control(nb, i18n_get(lang, STR_CLUBS_NAME_LABEL));
        render_draw_rect_2d(nb.x, nb.y, nb.w, nb.h, 0.96f, 0.99f, 0.90f, 0.96f);
        ui_draw_border_2d(nb, 2.0f, 0.08f, 0.12f, 0.06f, 0.65f);
        ui_draw_words_left(club->name ? club->name : "", nb.x + 14.0f, nb.y + 0.5f * nb.h, nb.w - 28.0f, body_sz, 0);
        if (state->focus == CLUBS_FOCUS_NAME) ui_draw_focus_ring(nb);
    }
    if (rect_in_vp(vp, layout->kit_copy)) {
        ui_draw_button(
            layout->kit_copy, i18n_get(lang, STR_CLUBS_COPY), label_sz, UI_BTN_NORMAL, state->focus == CLUBS_FOCUS_COPY,
            num_teams < MAX_LOADED_TEAMS, pointer
        );
    }
    if (rect_in_vp(vp, layout->kit_delete)) {
        const char* del_label =
            state->confirm_delete ? i18n_get(lang, STR_CLUBS_CONFIRM_DELETE) : i18n_get(lang, STR_CLUBS_DELETE);
        ui_draw_button(
            layout->kit_delete, del_label, label_sz, state->confirm_delete ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_DELETE, num_teams > 2, pointer
        );
    }

    // Pattern pills
    if (rect_in_vp(vp, layout->kit_pattern_label)) {
        ui_draw_words_left(
            i18n_get(lang, STR_CLUBS_PATTERN_LABEL), layout->kit_pattern_label.x,
            layout->kit_pattern_label.y + 0.5f * layout->kit_pattern_label.h, layout->kit_pattern_label.w, cap_sz, 0
        );
    }
    const StringId pat_labels[4] = {
        STR_CLUBS_PAT_SOLID, STR_CLUBS_PAT_PINSTRIPE, STR_CLUBS_PAT_HOOPS, STR_CLUBS_PAT_WIDE
    };
    for (int p = 0; p < 4; p++) {
        if (!rect_in_vp(vp, layout->kit_pattern[p])) continue;
        ui_draw_button(
            layout->kit_pattern[p], i18n_get(lang, pat_labels[p]), label_sz,
            ((int)kit->pattern == p) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == CLUBS_FOCUS_PATTERN + p, 1,
            pointer
        );
    }
    if (rect_in_vp(vp, layout->kit_pants_stripe)) {
        ui_draw_button(
            layout->kit_pants_stripe, i18n_get(lang, STR_CLUBS_PANTS_STRIPE), label_sz,
            kit->pants_pinstripe ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == CLUBS_FOCUS_PANTS_STRIPE, 1, pointer
        );
    }
    if (rect_in_vp(vp, layout->kit_random_colors)) {
        ui_draw_button(
            layout->kit_random_colors, i18n_get(lang, STR_CLUBS_RANDOM_COLORS), label_sz, UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_RANDOM_COLORS, 1, pointer
        );
    }

    // Kit part pills with live color dot
    const StringId part_labels[6] = {
        STR_CLUBS_PART_JERSEY, STR_CLUBS_PART_STRIPE, STR_CLUBS_PART_SLEEVES,
        STR_CLUBS_PART_PANTS,  STR_CLUBS_PART_PANEL,  STR_CLUBS_PART_HELMET,
    };
    for (int part = 0; part < 6; part++) {
        const UiRect pr = layout->kit_part[part];
        if (!rect_in_vp(vp, pr)) continue;
        const char* lbl = i18n_get(lang, part_labels[part]);
        const int selected = (state->kit_part == part);
        const int focused = (state->focus == CLUBS_FOCUS_PART + part);
        const UiButtonResult st = ui_button_interact(pr, pointer, 1);
        const int light = ui_draw_row_bg(pr, lbl, focused, selected, st.hovered, st.pressed, 0);
        const KitColor c = kit_part_value(kit, part);
        const float ds = 16.0f;
        const UiRect dot = {pr.x + 10.0f, pr.y + 0.5f * (pr.h - ds), ds, ds};
        render_draw_rect_2d(dot.x, dot.y, dot.w, dot.h, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
        ui_draw_border_2d(dot, 1.5f, 0.08f, 0.12f, 0.05f, 0.85f);
        const float text_x = dot.x + dot.w + 8.0f;
        const float text_w = (pr.x + pr.w - 8.0f) - text_x;
        const float tr = light ? 0.95f : 0.0f;
        const float tg = light ? 0.99f : 0.0f;
        const float tb = light ? 0.86f : 0.0f;
        ui_draw_words_fitted(lbl, text_x + 0.5f * text_w, pr.y + 0.5f * pr.h, text_w, label_sz, tr, tg, tb, 1.0f);
    }

    // 18-color athletic swatch grid
    const KitColor active_color = kit_part_value(kit, state->kit_part);
    for (int i = 0; i < CLUBS_PALETTE_COUNT; i++) {
        const UiRect sr = layout->kit_swatch[i];
        if (!rect_in_vp(vp, sr)) continue;
        const KitColor c = CLUBS_PALETTE[i];
        char hex[8];
        kit_format_hex_color(c, hex);
        ui_audit_control(sr, hex);
        const int matches = (c.r == active_color.r && c.g == active_color.g && c.b == active_color.b);
        const UiButtonResult st = ui_button_interact(sr, pointer, 1);

        render_draw_rect_2d(sr.x, sr.y, sr.w, sr.h, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
        if (state->focus == CLUBS_FOCUS_SWATCH + i) ui_draw_focus_ring(sr);
        if (matches) {
            ui_draw_border_2d(sr, 4.0f, 0.08f, 0.12f, 0.05f, 0.95f);
            UiRect inner = {sr.x + 4.0f, sr.y + 4.0f, sr.w - 8.0f, sr.h - 8.0f};
            ui_draw_border_2d(inner, 2.5f, 0.98f, 0.99f, 0.90f, 0.95f);
        } else if (st.hovered) {
            ui_draw_border_2d(sr, 3.0f, 0.08f, 0.12f, 0.05f, 0.85f);
        } else {
            ui_draw_border_2d(sr, 1.5f, 0.08f, 0.12f, 0.05f, 0.55f);
        }
    }
}

static void draw_stat_badge(UiRect r, int value, int is_power, const char* short_label, const UiMetrics* m)
{
    const float rr = is_power ? 0.76f : 0.12f;
    const float rg = is_power ? 0.24f : 0.54f;
    const float rb = is_power ? 0.18f : 0.30f;
    render_draw_rect_2d(r.x, r.y, r.w, r.h, rr, rg, rb, 0.90f);
    ui_draw_border_2d(r, 1.5f, 0.08f, 0.12f, 0.05f, 0.65f);

    char digit[8];
    snprintf(digit, sizeof(digit), "%d", value);
    const UiTextSize cap = ui_text(m, UI_TEXT_CAPTION);
    const UiTextSize lbl = ui_text(m, UI_TEXT_LABEL);
    const float label_need =
        short_label
            ? font_atlas_measure_width(get_font_atlas(), short_label, (unsigned int)strlen(short_label), cap.least)
            : 0.0f;
    if (short_label && label_need + 8.0f <= r.w && cap.units + lbl.units <= r.h + 4.0f) {
        ui_draw_words_fitted(
            short_label, r.x + 0.5f * r.w, r.y + r.h * 0.28f, r.w - 6.0f, cap, 0.95f, 0.99f, 0.88f, 0.95f
        );
        ui_draw_words_fitted(digit, r.x + 0.5f * r.w, r.y + r.h * 0.72f, r.w - 6.0f, lbl, 0.98f, 1.0f, 0.92f, 1.0f);
    } else {
        ui_draw_words_fitted(digit, r.x + 0.5f * r.w, r.y + 0.5f * r.h, r.w - 4.0f, lbl, 0.98f, 1.0f, 0.92f, 1.0f);
    }
}

static void draw_clubs_roster_tab(
    const ClubsMenuState* state, const ClubsLayout* layout, const TeamData* club, const UiMetrics* m,
    const PointerState* pointer, Language lang
)
{
    const UiRect vp = layout->workspace_viewport;
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);
    const int pcount = club_player_count(club);

    if (rect_in_vp(vp, layout->roster_header)) {
        const float hcy = layout->roster_header.y + 0.5f * layout->roster_header.h;
        if (layout->work_wide) {
            ui_draw_words_left(
                i18n_get(lang, STR_COL_NAME), layout->roster_name[0].x, hcy, layout->roster_name[0].w, cap_sz, 0
            );
            const float spd_cx =
                0.5f * (layout->roster_spd_dec[0].x + layout->roster_spd_inc[0].x + layout->roster_spd_inc[0].w);
            const float pwr_cx =
                0.5f * (layout->roster_pwr_dec[0].x + layout->roster_pwr_inc[0].x + layout->roster_pwr_inc[0].w);
            ui_draw_words_fitted(i18n_get(lang, STR_COL_SPEED), spd_cx, hcy, 160.0f, cap_sz, 0.0f, 0.0f, 0.0f, 1.0f);
            ui_draw_words_fitted(i18n_get(lang, STR_COL_POWER), pwr_cx, hcy, 160.0f, cap_sz, 0.0f, 0.0f, 0.0f, 1.0f);
        } else {
            const float half_w = 0.5f * (layout->roster_header.w - 10.0f);
            const float ds = 14.0f;
            const UiRect sdot = {layout->roster_header.x + 8.0f, hcy - 0.5f * ds, ds, ds};
            render_draw_rect_2d(sdot.x, sdot.y, sdot.w, sdot.h, 0.12f, 0.54f, 0.30f, 0.92f);
            ui_draw_border_2d(sdot, 1.5f, 0.08f, 0.12f, 0.05f, 0.65f);
            ui_draw_words_left(i18n_get(lang, STR_COL_SPEED), sdot.x + ds + 8.0f, hcy, half_w - ds - 16.0f, cap_sz, 0);
            const UiRect pdot = {layout->roster_header.x + half_w + 18.0f, hcy - 0.5f * ds, ds, ds};
            render_draw_rect_2d(pdot.x, pdot.y, pdot.w, pdot.h, 0.76f, 0.24f, 0.18f, 0.92f);
            ui_draw_border_2d(pdot, 1.5f, 0.08f, 0.12f, 0.05f, 0.65f);
            ui_draw_words_left(i18n_get(lang, STR_COL_POWER), pdot.x + ds + 8.0f, hcy, half_w - ds - 16.0f, cap_sz, 0);
        }
    }

    const char* spd_lbl = layout->work_wide ? NULL : i18n_get(lang, STR_COL_SPEED);
    const char* pwr_lbl = layout->work_wide ? NULL : i18n_get(lang, STR_COL_POWER);

    for (int i = 0; i < pcount; i++) {
        const UiRect row = layout->roster_row[i];
        if (!rect_in_vp(vp, row)) continue;
        const int row_focus = state->focus - (CLUBS_FOCUS_ROSTER + i * ROSTER_COLS);
        const int focused = (row_focus >= 0 && row_focus < ROSTER_COLS);
        ui_draw_row_bg(row, NULL, 0, 0, focused, 0, 0);

        char slot_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(slot_str, sizeof(slot_str), "%d.", i + 1);
        } else {
            snprintf(slot_str, sizeof(slot_str), "%s%d", i18n_get(lang, STR_JOKER_SHORT), i - PLAYERS_IN_TEAM + 1);
        }
        const UiRect nb = layout->roster_name[i];
        ui_draw_words_left(slot_str, row.x + 8.0f, nb.y + 0.5f * nb.h, nb.x - row.x - 10.0f, cap_sz, 0);

        const int name_col_focus = (row_focus == ROSTER_COL_NAME);
        const char* pname = club->players[i].name ? club->players[i].name : "";
        ui_audit_control(nb, pname);
        render_draw_rect_2d(nb.x, nb.y, nb.w, nb.h, 0.96f, 0.99f, 0.90f, name_col_focus ? 0.96f : 0.78f);
        ui_draw_border_2d(nb, name_col_focus ? 2.5f : 1.5f, 0.08f, 0.16f, 0.05f, name_col_focus ? 0.90f : 0.45f);
        ui_draw_words_left(pname, nb.x + 10.0f, nb.y + 0.5f * nb.h, nb.w - 20.0f, label_sz, 0);
        if (name_col_focus) ui_draw_focus_ring(nb);

        // Speed stepper: - n +
        ui_draw_button(
            layout->roster_spd_dec[i], "-", label_sz, UI_BTN_SUBTLE, row_focus == ROSTER_COL_SPEED_DEC, 1, pointer
        );
        draw_stat_badge(layout->roster_spd_val[i], club->players[i].speed, 0, spd_lbl, m);
        ui_draw_button(
            layout->roster_spd_inc[i], "+", label_sz, UI_BTN_SUBTLE, row_focus == ROSTER_COL_SPEED_INC, 1, pointer
        );

        // Power stepper: - n +
        ui_draw_button(
            layout->roster_pwr_dec[i], "-", label_sz, UI_BTN_SUBTLE, row_focus == ROSTER_COL_POWER_DEC, 1, pointer
        );
        draw_stat_badge(layout->roster_pwr_val[i], club->players[i].power, 1, pwr_lbl, m);
        ui_draw_button(
            layout->roster_pwr_inc[i], "+", label_sz, UI_BTN_SUBTLE, row_focus == ROSTER_COL_POWER_INC, 1, pointer
        );

        // Up / Down reorder buttons
        ui_draw_button(layout->roster_up[i], "^", label_sz, UI_BTN_SUBTLE, row_focus == ROSTER_COL_UP, i > 0, pointer);
        ui_draw_button(
            layout->roster_down[i], "v", label_sz, UI_BTN_SUBTLE, row_focus == ROSTER_COL_DOWN, i + 1 < pcount, pointer
        );
    }

    if (rect_in_vp(vp, layout->roster_note)) {
        draw_text_block_2d(
            i18n_get(lang, STR_ROSTER_NAMES_NOTE), layout->roster_note.x, layout->roster_note.y, layout->roster_note.w,
            cap_sz, cap_sz.units * 1.35f
        );
    }
}

static void draw_import_modal(
    const ClubsMenuState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const ClubsImportLayout il = clubs_import_layout(state->import_count, ui);
    const UiTextSize head_sz = ui_text(m, UI_TEXT_HEADING);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);
    const UiTextSize cap_sz = ui_text(m, UI_TEXT_CAPTION);

    ui_draw_veil(screen, 0.58f);
    ui_draw_translucent_panel(il.modal);

    ui_draw_words_left(
        i18n_get(lang, STR_CLUBS_IMPORT_TITLE), il.title.x, il.title.y + 0.5f * il.title.h, il.title.w, head_sz, 0
    );
    char short_dir[PATH_MAX];
    platform_path_for_people(state->import_dir, short_dir, sizeof(short_dir));
    char folder_line[PATH_MAX + 32];
    snprintf(folder_line, sizeof(folder_line), i18n_get(lang, STR_CLUBS_IMPORT_FOLDER_FMT), short_dir);
    ui_draw_words_left(folder_line, il.folder.x, il.folder.y + 0.5f * il.folder.h, il.folder.w, cap_sz, 0);

    const UiRect vp = il.list.viewport;
    render_draw_rect_2d(vp.x, vp.y, vp.w, vp.h, 0.90f, 0.96f, 0.78f, 0.85f);
    ui_draw_border_2d(vp, 2.0f, 0.08f, 0.12f, 0.05f, 0.50f);

    if (state->import_count <= 0) {
        const UiRect in = ui_inset(vp, 20.0f);
        draw_text_block_2d(
            i18n_get(lang, STR_CLUBS_IMPORT_EMPTY_HINT), in.x, in.y + 18.0f, in.w, label_sz, label_sz.units * 1.4f
        );
    } else {
        const float content_h = ui_scroll_list_content_height(&il.list);
        render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
        for (int i = 0; i < state->import_count; i++) {
            const UiRect row = ui_scroll_list_row_rect(&il.list, &state->import_scroll, i);
            if (row.y + row.h < vp.y || row.y > vp.y + vp.h) continue;
            const int selected = (i == state->import_selected);
            const UiButtonResult st = ui_button_interact(row, pointer, 1);
            const int light = ui_draw_row_bg(
                row, state->import_items[i].club_name, selected && state->import_focus == IMPORT_FOCUS_LIST, selected,
                st.hovered, st.pressed, 0
            );
            const float cy = row.y + 0.5f * row.h;
            ui_draw_kit_swatch((UiRect){row.x + 12.0f, cy - 14.0f, 22.0f, 28.0f}, &state->import_items[i].kit);
            const float name_x = row.x + 44.0f;
            if (row.w >= 520.0f) {
                const float file_w = row.w * 0.36f;
                const float name_w = (row.x + row.w - file_w - 18.0f) - name_x;
                ui_draw_words_left(state->import_items[i].club_name, name_x, cy, name_w, label_sz, light);
                ui_draw_words_right(state->import_items[i].filename, row.x + row.w - 12.0f, cy, file_w, cap_sz, light);
            } else {
                ui_draw_words_left(
                    state->import_items[i].club_name, name_x, cy, row.x + row.w - name_x - 10.0f, label_sz, light
                );
            }
        }
        render_clear_scissor_2d();
        ui_draw_scrollbar(vp, content_h, il.list.scrollbar_w, &state->import_scroll, pointer);
        if (state->import_focus == IMPORT_FOCUS_LIST) ui_draw_focus_ring(vp);
    }

    ui_draw_button(
        il.btn_import, i18n_get(lang, STR_CLUBS_IMPORT), label_sz, UI_BTN_PRIMARY,
        state->import_focus == IMPORT_FOCUS_IMPORT, state->import_count > 0, pointer
    );
    ui_draw_button(
        il.btn_refresh, i18n_get(lang, STR_CLUBS_IMPORT_REFRESH), label_sz, UI_BTN_SUBTLE,
        state->import_focus == IMPORT_FOCUS_REFRESH, 1, pointer
    );
    ui_draw_button(
        il.btn_close, i18n_get(lang, STR_CLUBS_IMPORT_CLOSE), label_sz, UI_BTN_NORMAL,
        state->import_focus == IMPORT_FOCUS_CLOSE, 1, pointer
    );
}

void draw_clubs_menu(
    const ClubsMenuState* state, const TeamData* teams, int num_teams, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    const PointerState* bg_pointer = (state->editing_target != 0 || state->import_open) ? NULL : pointer;
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    const UiMetrics* m = &ui->metrics;
    const TeamData* club =
        (teams && state->selected_club >= 0 && state->selected_club < num_teams) ? &teams[state->selected_club] : NULL;
    const ClubsLayout layout = clubs_layout(state, num_teams, club ? club->num_players : 0, ui, lang);
    const UiTextSize label_sz = ui_text(m, UI_TEXT_LABEL);

    // Status message (export/import/saved/failed) shown cleanly as the heading subtitle when no tabs occupy the bar.
    char status_buf[256] = "";
    const char* subtitle = NULL;
    if (state->status_flash > 0) {
        if (state->status_arg[0] != '\0') {
            snprintf(status_buf, sizeof(status_buf), i18n_get(lang, state->status_id), state->status_arg);
        } else {
            snprintf(status_buf, sizeof(status_buf), "%s", i18n_get(lang, state->status_id));
        }
        subtitle = status_buf;
    } else if (state->saved_flash > 0 || state->write_status == WRITE_FAILED) {
        const StringId sid = state->write_status == WRITE_PENDING  ? STR_SAVING
                             : state->write_status == WRITE_FAILED ? STR_SAVE_FAILED
                                                                   : STR_CONTROLS_SAVED;
        subtitle = i18n_get(lang, sid);
    }

    if (layout.wide || !layout.editing) {
        ui_draw_heading(layout.at.heading, i18n_get(lang, STR_CLUBS_TITLE), subtitle, m);

        ui_draw_panel(layout.left_panel);
        if (teams && num_teams > 0) {
            ui_draw_team_list(
                &layout.club_list, &state->club_scroll, teams, state->selected_club, m, bg_pointer, screen
            );
            if (state->focus == CLUBS_FOCUS_LIST) ui_draw_focus_ring(layout.club_list.viewport);
        }

        ui_draw_button(
            layout.btn_export, i18n_get(lang, STR_CLUBS_EXPORT), label_sz, UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_EXPORT, state->write_status != WRITE_PENDING, bg_pointer
        );
        ui_draw_button(
            layout.btn_import, i18n_get(lang, STR_CLUBS_IMPORT), label_sz, UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_IMPORT, state->write_status != WRITE_PENDING, bg_pointer
        );
        const char* reset_label =
            i18n_get(lang, state->confirm_reset ? STR_CLUBS_CONFIRM_RESET : STR_CLUBS_RESET_EDITS);
        ui_draw_button(
            layout.btn_reset, reset_label, label_sz, state->confirm_reset ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_RESET, state->write_status != WRITE_PENDING, bg_pointer
        );
    }
    if (state->write_status == WRITE_FAILED) {
        if (!layout.wide && layout.editing && subtitle && layout.at.beside.w > 0.0f) {
            ui_draw_words_left(
                subtitle, layout.at.beside.x, layout.at.beside.y + 0.5f * layout.at.beside.h, layout.at.beside.w,
                ui_text(m, UI_TEXT_CAPTION), 0
            );
        }
        ui_draw_button(
            layout.btn_retry, i18n_get(lang, STR_CLUBS_RETRY_SAVE), label_sz, UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_RETRY, 1, bg_pointer
        );
    }

    if (layout.editing) {
        const char* tab_labels[2] = {i18n_get(lang, STR_CLUBS_TAB_KIT), i18n_get(lang, STR_CLUBS_TAB_ROSTER)};
        ui_draw_tab_strip(
            &layout.tabs, tab_labels, state->active_tab, label_sz, state->focus == CLUBS_FOCUS_TABS, bg_pointer
        );
        ui_draw_panel(layout.workspace_panel);

        if (club != NULL) {
            const UiRect vp = layout.workspace_viewport;
            const PointerState* vp_ptr = (bg_pointer && !bg_pointer->dragging && !state->work_scroll.thumb_drag &&
                                          ui_rect_contains(vp, bg_pointer->x, bg_pointer->y))
                                             ? bg_pointer
                                             : NULL;
            render_set_scissor_2d(screen, vp.x - 6.0f, vp.y - 6.0f, vp.w + 12.0f, vp.h + 12.0f);
            if (state->active_tab == 0) {
                draw_clubs_kit_tab(state, &layout, club, num_teams, m, vp_ptr, lang);
            } else {
                draw_clubs_roster_tab(state, &layout, club, m, vp_ptr, lang);
            }
            render_clear_scissor_2d();
            ui_draw_scrollbar(vp, layout.work_content_h, UI_SCROLLBAR_WIDTH, &state->work_scroll, bg_pointer);
        }
    }

    if (state->editing_target != 0) {
        ui_draw_keyboard(&state->keyboard, state->edit_buf, pointer, ui, screen, lang);
    } else if (state->import_open) {
        draw_import_modal(state, pointer, ui, screen, lang);
    }
}
