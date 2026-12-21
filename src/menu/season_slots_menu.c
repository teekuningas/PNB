#include "season_slots_menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "font.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "platform.h"
#include "season_hub_menu.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define SLOTS_MOST_W 1360.0f
#define SLOTS_WIDE_CARD 680.0f
#define SLOTS_ROW_GAP 14.0f
#define SLOTS_DEL_GAP 14.0f
#define SLOTS_STACK_GAP 8.0f

static float slots_delete_width(const UiMetrics* metrics, Language lang)
{
    const char* labels[2] = {i18n_get(lang, STR_SEASON_DELETE), i18n_get(lang, STR_CLUBS_CONFIRM_DELETE)};
    const UiTextSize size = ui_text(metrics, UI_TEXT_LABEL);
    const float min_font = size.least > 0.78f * size.units ? size.least : 0.78f * size.units;
    float w =
        ui_labels_least_width(get_font_atlas(), labels, 2, (UiTextSize){size.units, min_font}, UI_BUTTON_TEXT_INSET);
    return w < UI_LESSER_WIDTH ? UI_LESSER_WIDTH : w;
}

SeasonSlotsLayout season_slots_layout(int count, const UiFrame* ui, Language lang)
{
    const UiMetrics* m = &ui->metrics;
    const UiScaffoldNeeds needs = {.most_w = SLOTS_MOST_W};
    SeasonSlotsLayout layout = {.at = ui_scaffold(ui, &needs), .row_gap = SLOTS_ROW_GAP};
    layout.viewport = layout.at.body;

    const float control_h = ui_control_height(m);
    const float body_h = ui_text(m, UI_TEXT_BODY).units;
    const float label_h = ui_text(m, UI_TEXT_LABEL).units;
    layout.del_w = slots_delete_width(m, lang);

    // Compute once without scrollbar, and re-check if overflow narrows the cards across the wide/narrow fold.
    for (int pass = 0; pass < 2; pass++) {
        const float sb = (pass == 1) ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
        const float avail_w = layout.viewport.w - sb;
        layout.wide_card = (avail_w >= SLOTS_WIDE_CARD) ? 1 : 0;
        if (layout.wide_card) {
            float h = body_h + label_h + 52.0f;
            if (h < control_h + 28.0f) h = control_h + 28.0f;
            if (h < 114.0f) h = 114.0f;
            layout.info_h = h;
            layout.row_h = h;
        } else {
            float ih = body_h + label_h + 46.0f;
            if (ih < control_h + 24.0f) ih = control_h + 24.0f;
            if (ih < 106.0f) ih = 106.0f;
            layout.info_h = ih;
            layout.row_h = ih + SLOTS_STACK_GAP + control_h;
        }
        layout.content_h = (count > 0) ? ((float)count * (layout.row_h + layout.row_gap) - layout.row_gap) : 0.0f;
        layout.has_scrollbar = (ui_scroll_max_offset(layout.content_h, layout.viewport.h) > 0.0f) ? 1 : 0;
        if (pass == 0 && !layout.has_scrollbar) break;
    }
    return layout;
}

static UiRect slots_row_bounds(const SeasonSlotsLayout* layout, float scroll_y, int row)
{
    const float sb = layout->has_scrollbar ? (UI_SCROLLBAR_WIDTH + 10.0f) : 0.0f;
    const float y = layout->viewport.y + (float)row * (layout->row_h + layout->row_gap) - scroll_y;
    return (UiRect){layout->viewport.x, y, layout->viewport.w - sb, layout->row_h};
}

UiRect season_slots_load_rect(const SeasonSlotsLayout* layout, float scroll_y, int row)
{
    const UiRect r = slots_row_bounds(layout, scroll_y, row);
    if (layout->wide_card) {
        return ui_cut_right(r, layout->del_w, SLOTS_DEL_GAP).rest;
    }
    return (UiRect){r.x, r.y, r.w, layout->info_h};
}

UiRect season_slots_delete_rect(const SeasonSlotsLayout* layout, float scroll_y, int row)
{
    const UiRect r = slots_row_bounds(layout, scroll_y, row);
    if (layout->wide_card) {
        const UiRect strip = ui_cut_right(r, layout->del_w, SLOTS_DEL_GAP).strip;
        const float h = layout->row_h - 36.0f >= 64.0f ? (layout->row_h - 36.0f) : 64.0f;
        const float clamped_h = h > strip.h ? strip.h : h;
        return (UiRect){strip.x, strip.y + 0.5f * (strip.h - clamped_h), strip.w, clamped_h};
    }
    const float del_h = layout->row_h - layout->info_h - SLOTS_STACK_GAP;
    const float del_w = layout->del_w < r.w ? layout->del_w : r.w;
    return (UiRect){r.x + r.w - del_w, r.y + layout->info_h + SLOTS_STACK_GAP, del_w, del_h};
}

static int season_entry_comes_before(const SeasonSaveSlotInfo* sa, const SeasonSaveSlotInfo* sb)
{
    // Valid entries ahead of unreadable ones; most recently updated first.
    const int a_ok = (sa->status == SEASON_LOAD_OK);
    const int b_ok = (sb->status == SEASON_LOAD_OK);
    if (a_ok != b_ok) return a_ok > b_ok;
    if (sa->updated_at != sb->updated_at) return sa->updated_at > sb->updated_at;
    return strcmp(sa->filename, sb->filename) > 0;
}

static int first_enabled_focus(const SeasonSlotsState* state)
{
    for (int i = 0; i < state->count; i++) {
        if (state->info[i].status == SEASON_LOAD_OK) return i * 2;
    }
    return (state->count > 0) ? 1 : 0;
}

// The names of the season files saved last, at most SEASON_LIST_MAX; the directory's own order says nothing.
static int newest_season_files(const char* dir, char out[SEASON_LIST_MAX][256])
{
    enum { FILES_MAX = 1024 };
    char (*names)[256] = calloc(FILES_MAX, sizeof(*names));
    if (names == NULL) return 0;
    long long saved_at[SEASON_LIST_MAX];
    int count = 0;
    const int found = platform_list_dir_xml_files(dir, names, FILES_MAX);
    for (int i = 0; i < found; i++) {
        char path[PATH_MAX];
        const int written = snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        if (written < 0 || (size_t)written >= sizeof(path)) continue;
        const long long at = platform_file_mtime(path);
        int place = count;
        while (place > 0 && saved_at[place - 1] < at)
            place--;
        if (place == SEASON_LIST_MAX) continue;
        const int moved = (count < SEASON_LIST_MAX ? count : SEASON_LIST_MAX - 1) - place;
        memmove(&saved_at[place + 1], &saved_at[place], (size_t)moved * sizeof(saved_at[0]));
        memmove(out[place + 1], out[place], (size_t)moved * sizeof(out[0]));
        saved_at[place] = at;
        memcpy(out[place], names[i], sizeof(out[0]));
        if (count < SEASON_LIST_MAX) count++;
    }
    free(names);
    return count;
}

static void scan_saved_seasons(SeasonSlotsState* state)
{
    state->count = 0;
    state->confirm_delete = -1;

    char dir[PATH_MAX];
    if (platform_get_profile_seasons_dir(dir, sizeof(dir)) != 0) return;

    char names[SEASON_LIST_MAX][256];
    const int found = newest_season_files(dir, names);
    for (int i = 0; i < found && state->count < SEASON_LIST_MAX; i++) {
        char path[PATH_MAX];
        int written = snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        if (written < 0 || (size_t)written >= sizeof(path)) continue;

        SeasonSaveSlotInfo* info = &state->info[state->count];
        memset(info, 0, sizeof(*info));
        memcpy(info->filename, names[i], sizeof(info->filename));
        info->filename[sizeof(info->filename) - 1u] = '\0';
        info->updated_at = platform_file_mtime(path);
        info->status = SEASON_LOAD_INVALID;

        Season* s = season_load(path, &info->status);
        if (s) {
            snprintf(info->season_id, sizeof(info->season_id), "%s", s->id);
            if (s->updated_at > 0) info->updated_at = s->updated_at;
            info->has_regular_season = s->config.regular_format != SEASON_REGULAR_NONE;
            info->phase = s->phase;
            info->current_round = s->current_round;
            info->num_regular_rounds = s->num_regular_rounds;
            info->playoff_step = s->playoff_round_step;
            info->has_bronze = s->series[SEASON_SERIES_BRONZE].active;
            if (s->user_club >= 0 && s->user_club < s->num_clubs) {
                snprintf(info->user_club_name, sizeof(info->user_club_name), "%s", s->clubs[s->user_club].name);
                info->user_club_kit = s->clubs[s->user_club].kit;
            }
            if (s->gold_club >= 0 && s->gold_club < s->num_clubs) {
                snprintf(info->champion_name, sizeof(info->champion_name), "%s", s->clubs[s->gold_club].name);
            }
            season_destroy(s);
        }
        state->count++;
    }

    for (int i = 1; i < state->count; i++) {
        SeasonSaveSlotInfo key = state->info[i];
        int j = i - 1;
        while (j >= 0 && season_entry_comes_before(&key, &state->info[j])) {
            state->info[j + 1] = state->info[j];
            j--;
        }
        state->info[j + 1] = key;
    }

    const int max_items = state->count * 2;
    if (max_items <= 0) {
        state->focus = 0;
    } else if (state->focus < 0 || state->focus >= max_items ||
               ((state->focus % 2) == 0 && state->info[state->focus / 2].status != SEASON_LOAD_OK)) {
        state->focus = first_enabled_focus(state);
    }
}

static void clamp_slots_scroll(SeasonSlotsState* state, const UiFrame* ui, Language lang)
{
    const SeasonSlotsLayout layout = season_slots_layout(state->count, ui, lang);
    const float max_scroll = ui_scroll_max_offset(layout.content_h, layout.viewport.h);
    if (state->scroll.scroll_y > max_scroll) state->scroll.scroll_y = max_scroll;
    if (state->scroll.scroll_y < 0.0f) state->scroll.scroll_y = 0.0f;
}

static int season_entry_path(char* out, size_t max_len, const SeasonSaveSlotInfo* info)
{
    char dir[PATH_MAX];
    if (!info || info->filename[0] == '\0' || platform_get_profile_seasons_dir(dir, sizeof(dir)) != 0) return 1;
    int written = snprintf(out, max_len, "%s/%s", dir, info->filename);
    return (written < 0 || (size_t)written >= max_len) ? 1 : 0;
}

static int load_season_entry(Season** season_ref, const SeasonSaveSlotInfo* info)
{
    char path[PATH_MAX];
    if (season_entry_path(path, sizeof(path), info) != 0) return 1;
    Season* loaded = season_load(path, NULL);
    if (!loaded) return 1;
    season_destroy((*season_ref));
    (*season_ref) = loaded;
    return 0;
}

void enter_season_slots(SeasonSlotsState* state)
{
    memset(state, 0, sizeof(*state));
    state->confirm_delete = -1;
    state->write_status = WRITE_COMPLETE;
    scan_saved_seasons(state);
}

static void seasons_focus_items(
    const SeasonSlotsState* state, const SeasonSlotsLayout* layout, int clip_scroll,
    UiFocusItem items[SEASON_LIST_MAX * 2]
)
{
    const float sy = state->scroll.scroll_y;
    const UiRect vp = layout->viewport;
    for (int i = 0; i < state->count; i++) {
        const UiRect load_r = season_slots_load_rect(layout, sy, i);
        const UiRect del_r = season_slots_delete_rect(layout, sy, i);
        const int load_ok = state->info[i].status == SEASON_LOAD_OK;
        const int del_ok = state->write_status != WRITE_PENDING;
        items[i * 2] = clip_scroll ? ui_scroll_focus_item(vp, load_r, load_ok, state->focus == i * 2)
                                   : (UiFocusItem){load_r, load_ok};
        items[i * 2 + 1] = clip_scroll ? ui_scroll_focus_item(vp, del_r, del_ok, state->focus == i * 2 + 1)
                                       : (UiFocusItem){del_r, del_ok};
    }
}

static ScreenResult
seasons_activate(SeasonSlotsState* state, int chosen, Season** season_ref, const UiFrame* ui, Language lang)
{
    const int row = chosen / 2;
    const int is_delete = (chosen % 2) == 1;
    if (row < 0 || row >= state->count) return SCREEN_STAY;

    if (!is_delete) {
        state->confirm_delete = -1;
        state->load_failed = load_season_entry(season_ref, &state->info[row]);
        if (state->load_failed) {
            scan_saved_seasons(state);
            clamp_slots_scroll(state, ui, lang);
        }
        return state->load_failed ? SCREEN_STAY : SCREEN_DONE;
    }

    if (state->confirm_delete != row) {
        state->confirm_delete = row;
        return SCREEN_STAY;
    }

    char path[PATH_MAX];
    state->confirm_delete = -1;
    state->load_failed = 0;
    if (season_entry_path(path, sizeof(path), &state->info[row]) != 0) {
        state->write_status = WRITE_FAILED;
        return SCREEN_STAY;
    }
    // If deleting the currently active in-memory season, release it so Resume doesn't revive a deleted save.
    if (season_ref && *season_ref && state->info[row].season_id[0] != '\0' &&
        strcmp((*season_ref)->id, state->info[row].season_id) == 0) {
        season_destroy(*season_ref);
        *season_ref = NULL;
    }
    snprintf(state->pending_delete_path, sizeof(state->pending_delete_path), "%s", path);
    state->write_status = platform_commit_file(path, NULL);
    if (state->write_status == WRITE_COMPLETE) {
        state->pending_delete_path[0] = '\0';
        scan_saved_seasons(state);
        clamp_slots_scroll(state, ui, lang);
    }
    return SCREEN_STAY;
}

ScreenResult update_season_slots(
    SeasonSlotsState* state, Season** season_ref, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang
)
{
    if (state->write_status == WRITE_PENDING) {
        state->write_status =
            (state->pending_delete_path[0] != '\0') ? platform_file_status(state->pending_delete_path) : WRITE_FAILED;
        if (state->write_status != WRITE_PENDING) {
            state->pending_delete_path[0] = '\0';
            scan_saved_seasons(state);
            clamp_slots_scroll(state, ui, lang);
        }
        return SCREEN_STAY;
    }

    const SeasonSlotsLayout layout = season_slots_layout(state->count, ui, lang);
    const UiRect vp = layout.viewport;
    if (state->count > 0) {
        ui_scroll_pane_update(&state->scroll, vp, layout.content_h, UI_SCROLLBAR_WIDTH, pointer);
    }

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) {
        if (state->confirm_delete >= 0) {
            state->confirm_delete = -1;
            return SCREEN_STAY;
        }
        return SCREEN_BACK;
    }

    if (state->count <= 0) return SCREEN_STAY;

    const int item_count = state->count * 2;
    UiFocusItem all_items[SEASON_LIST_MAX * 2];
    UiFocusItem visible_items[SEASON_LIST_MAX * 2];
    seasons_focus_items(state, &layout, 0, all_items);
    seasons_focus_items(state, &layout, 1, visible_items);

    const PointerState* vp_pointer = (pointer && !state->scroll.drag_active && !state->scroll.thumb_drag &&
                                      ui_rect_contains(vp, pointer->x, pointer->y))
                                         ? pointer
                                         : NULL;
    const int chosen = ui_focus_chosen(visible_items, item_count, vp_pointer, &nav, &state->focus);
    if (chosen >= 0) return seasons_activate(state, chosen, season_ref, ui, lang);

    const int prev_focus = state->focus;
    ui_scroll_pane_move_focus(
        &state->scroll, vp, layout.content_h, all_items, visible_items, item_count, 0, item_count, &state->focus,
        ui_nav_dir(&nav)
    );
    if (state->focus != prev_focus) {
        state->confirm_delete = -1;
    }
    return SCREEN_STAY;
}

void draw_season_slots(
    const SeasonSlotsState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const SeasonSlotsLayout layout = season_slots_layout(state->count, ui, lang);
    const char* subtitle = NULL;
    if (state->load_failed || state->write_status != WRITE_COMPLETE) {
        const StringId message = state->load_failed                     ? STR_SEASON_LOAD_FAILED
                                 : state->write_status == WRITE_PENDING ? STR_SAVING
                                                                        : STR_SEASON_SAVE_FAILED;
        subtitle = i18n_get(lang, message);
    }
    ui_draw_heading(layout.at.heading, i18n_get(lang, STR_SEASON_LOAD_TITLE), subtitle, m);

    const UiRect vp = layout.viewport;
    if (state->count <= 0) {
        const UiTextSize body = ui_text(m, UI_TEXT_BODY);
        const UiRect card = ui_rest(vp, 180.0f);
        ui_draw_panel(card);
        const UiRect inner = ui_inset(card, 32.0f);
        const float line_h = body.units * 1.4f;
        draw_text_block_2d(i18n_get(lang, STR_SEASON_NO_SAVES), inner.x, inner.y + 24.0f, inner.w, body, line_h);
        return;
    }

    const PointerState* vp_pointer = (pointer && !state->scroll.drag_active && !state->scroll.thumb_drag &&
                                      ui_rect_contains(vp, pointer->x, pointer->y))
                                         ? pointer
                                         : NULL;

    const UiTextSize name_text = ui_text(m, UI_TEXT_BODY);
    const UiTextSize detail_text = ui_text(m, UI_TEXT_LABEL);
    const float sy = state->scroll.scroll_y;
    render_set_scissor_2d(screen, vp.x - 6.0f, vp.y - 6.0f, vp.w + 12.0f, vp.h + 12.0f);
    for (int i = 0; i < state->count; i++) {
        const UiRect r = season_slots_load_rect(&layout, sy, i);
        const UiRect del = season_slots_delete_rect(&layout, sy, i);
        const float top = r.y;
        const float bot = (del.y + del.h > r.y + r.h) ? (del.y + del.h) : (r.y + r.h);
        if (bot < vp.y || top > vp.y + vp.h) continue;

        const SeasonSaveSlotInfo* info = &state->info[i];
        const int enabled = state->write_status != WRITE_PENDING && info->status == SEASON_LOAD_OK;
        const char* audit = enabled ? info->user_club_name : NULL;
        UiButtonResult st = ui_button_interact(r, vp_pointer, enabled);
        const int light = ui_draw_row_bg(r, audit, state->focus == i * 2, 0, st.hovered, st.pressed, !enabled);

        if (info->status != SEASON_LOAD_OK) {
            const StringId caption =
                (info->status == SEASON_LOAD_UNSUPPORTED) ? STR_SEASON_SAVE_INCOMPATIBLE : STR_SEASON_LOAD_FAILED;
            const UiRect inner = ui_inset(r, 24.0f);
            ui_draw_words_left(i18n_get(lang, caption), inner.x, inner.y + 0.5f * inner.h, inner.w, detail_text, light);
        } else {
            const UiRect inner = ui_inset(r, 14.0f);
            const float swatch_w = 34.0f;
            const float swatch_h = inner.h < 56.0f ? inner.h : 56.0f;
            const UiCut kit = ui_cut_left(inner, swatch_w, 18.0f);
            ui_draw_kit_swatch(
                (UiRect){kit.strip.x, inner.y + 0.5f * (inner.h - swatch_h), swatch_w, swatch_h}, &info->user_club_kit
            );

            const float top_cy = inner.y + 0.5f * name_text.units + 4.0f;
            const float bot_cy = inner.y + inner.h - 0.5f * detail_text.units - 4.0f;
            ui_draw_words_left(info->user_club_name, kit.rest.x, top_cy, kit.rest.w, name_text, light);

            char detail[128];
            if (info->phase == SEASON_PHASE_FINISHED) {
                snprintf(detail, sizeof(detail), i18n_get(lang, STR_SEASON_SLOT_DONE_FMT), info->champion_name);
            } else if (info->phase == SEASON_PHASE_REGULAR) {
                snprintf(
                    detail, sizeof(detail), i18n_get(lang, STR_SEASON_SLOT_REG_FMT), info->current_round + 1,
                    info->num_regular_rounds
                );
            } else {
                snprintf(
                    detail, sizeof(detail), i18n_get(lang, STR_SEASON_SLOT_PO_FMT),
                    season_playoff_step_name(info->playoff_step, info->has_bronze, lang)
                );
            }
            ui_draw_words_left(detail, kit.rest.x, bot_cy, kit.rest.w, detail_text, light);
        }

        const int armed = (state->confirm_delete == i);
        const char* del_label = i18n_get(lang, armed ? STR_CLUBS_CONFIRM_DELETE : STR_SEASON_DELETE);
        ui_draw_button(
            del, del_label, detail_text, armed ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == i * 2 + 1,
            state->write_status != WRITE_PENDING, vp_pointer
        );
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, layout.content_h, UI_SCROLLBAR_WIDTH, &state->scroll, pointer);
}
