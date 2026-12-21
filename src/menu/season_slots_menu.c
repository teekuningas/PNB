#include "season_slots_menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "i18n.h"
#include "menu_helpers.h"
#include "platform.h"
#include "season_hub_menu.h"
#include "ui_draw.h"
#include "ui_layout.h"

#define SEASON_ROW_HEIGHT 112.0f
#define SEASON_ROW_GAP 14.0f
#define SEASON_ROW_STEP (SEASON_ROW_HEIGHT + SEASON_ROW_GAP)
#define SEASON_DELETE_W 188.0f
#define SEASON_DELETE_GAP 16.0f

static UiRect seasons_viewport(void)
{
    return (UiRect){252.0f, 162.0f, 1416.0f, 812.0f};
}

static float seasons_content_height(int count)
{
    if (count <= 0) return 0.0f;
    return (float)count * SEASON_ROW_STEP - SEASON_ROW_GAP;
}

static UiRect season_load_rect(const SeasonSlotsState* state, int row)
{
    const UiRect vp = seasons_viewport();
    const float content_h = seasons_content_height(state->count);
    const float scrollbar = (ui_scroll_max_offset(content_h, vp.h) > 0.0f) ? 30.0f : 0.0f;
    const float y = vp.y + 8.0f + (float)row * SEASON_ROW_STEP - state->scroll.scroll_y;
    const float w = vp.w - 16.0f - scrollbar - SEASON_DELETE_W - SEASON_DELETE_GAP;
    return (UiRect){vp.x + 8.0f, y, w, SEASON_ROW_HEIGHT};
}

static UiRect season_delete_rect(const SeasonSlotsState* state, int row)
{
    const UiRect load = season_load_rect(state, row);
    return (UiRect){load.x + load.w + SEASON_DELETE_GAP, load.y + 24.0f, SEASON_DELETE_W, 64.0f};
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
    const UiRect vp = seasons_viewport();
    const float max_scroll = ui_scroll_max_offset(seasons_content_height(state->count), vp.h);
    if (state->scroll.scroll_y > max_scroll) state->scroll.scroll_y = max_scroll;
    if (state->scroll.scroll_y < 0.0f) state->scroll.scroll_y = 0.0f;
}

static void ensure_row_visible(SeasonSlotsState* state, int row)
{
    if (row < 0 || row >= state->count) return;
    const UiRect vp = seasons_viewport();
    const float top = (float)row * SEASON_ROW_STEP;
    const float bottom = top + SEASON_ROW_HEIGHT;
    if (top < state->scroll.scroll_y) {
        state->scroll.scroll_y = top;
    } else if (bottom > state->scroll.scroll_y + vp.h) {
        state->scroll.scroll_y = bottom - vp.h;
    }
    const float max_scroll = ui_scroll_max_offset(seasons_content_height(state->count), vp.h);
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

static void seasons_focus_items(const SeasonSlotsState* state, UiFocusItem items[SEASON_LIST_MAX * 2])
{
    for (int i = 0; i < state->count; i++) {
        items[i * 2] = (UiFocusItem){season_load_rect(state, i), state->info[i].status == SEASON_LOAD_OK};
        items[i * 2 + 1] = (UiFocusItem){season_delete_rect(state, i), state->write_status != WRITE_PENDING};
    }
}

static ScreenResult seasons_activate(SeasonSlotsState* state, int chosen, Season** season_ref)
{
    const int row = chosen / 2;
    const int is_delete = (chosen % 2) == 1;
    if (row < 0 || row >= state->count) return SCREEN_STAY;

    if (!is_delete) {
        state->confirm_delete = -1;
        state->load_failed = load_season_entry(season_ref, &state->info[row]);
        if (state->load_failed) scan_saved_seasons(state);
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
    }
    return SCREEN_STAY;
}

ScreenResult update_season_slots(
    SeasonSlotsState* state, Season** season_ref, const KeyStates* keyStates, const PointerState* pointer
)
{
    if (state->write_status == WRITE_PENDING) {
        state->write_status =
            (state->pending_delete_path[0] != '\0') ? platform_file_status(state->pending_delete_path) : WRITE_FAILED;
        if (state->write_status != WRITE_PENDING) {
            state->pending_delete_path[0] = '\0';
            scan_saved_seasons(state);
        }
        return SCREEN_STAY;
    }

    const UiRect vp = seasons_viewport();
    const float content_h = seasons_content_height(state->count);
    if (state->count > 0) {
        ui_scroll_pane_update(&state->scroll, vp, content_h, 18.0f, pointer);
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
    UiFocusItem items[SEASON_LIST_MAX * 2];
    seasons_focus_items(state, items);

    const PointerState* vp_pointer = (pointer && !state->scroll.drag_active && !state->scroll.thumb_drag &&
                                      ui_rect_contains(vp, pointer->x, pointer->y))
                                         ? pointer
                                         : NULL;
    const int chosen = ui_focus_chosen(items, item_count, vp_pointer, &nav, &state->focus);
    if (chosen >= 0) return seasons_activate(state, chosen, season_ref);

    const int next_focus = ui_focus_neighbor(items, item_count, state->focus, ui_nav_dir(&nav));
    if (next_focus != state->focus) {
        state->confirm_delete = -1;
        state->focus = next_focus;
        ensure_row_visible(state, state->focus / 2);
    }
    return SCREEN_STAY;
}

void draw_season_slots(
    const SeasonSlotsState* state, const PointerState* pointer, const ScreenGeometry* screen, Language lang
)
{
    draw_text_2d(
        i18n_get(lang, STR_SEASON_LOAD_TITLE), VIRTUAL_WIDTH * 0.5f, 70.0f, ui_text_unchecked(68.0f), TEXT_ALIGN_CENTER
    );

    const UiRect vp = seasons_viewport();
    if (state->count <= 0) {
        draw_text_block_2d(
            i18n_get(lang, STR_SEASON_NO_SAVES), vp.x + 200.0f, vp.y + 160.0f, vp.w - 400.0f, ui_text_unchecked(36.0f),
            50.0f
        );
        return;
    }

    const PointerState* vp_pointer = (pointer && !state->scroll.drag_active && !state->scroll.thumb_drag &&
                                      ui_rect_contains(vp, pointer->x, pointer->y))
                                         ? pointer
                                         : NULL;
    const float content_h = seasons_content_height(state->count);

    const UiTextSize detail_text = ui_text_unchecked(25.0f);
    const UiTextSize label_text = ui_text_unchecked(30.0f);
    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < state->count; i++) {
        const UiRect r = season_load_rect(state, i);
        if (r.y + r.h < vp.y || r.y > vp.y + vp.h) continue;

        const SeasonSaveSlotInfo* info = &state->info[i];
        const int enabled = state->write_status != WRITE_PENDING && info->status == SEASON_LOAD_OK;
        UiButtonResult st = ui_button_interact(r, vp_pointer, enabled);
        int light = ui_draw_row_bg(r, NULL, state->focus == i * 2, 0, st.hovered, st.pressed, !enabled);
        float tr = light ? 0.96f : 0.08f;
        float tg = light ? 0.99f : 0.12f;
        float tb = light ? 0.86f : 0.05f;

        if (info->status != SEASON_LOAD_OK) {
            StringId caption =
                (info->status == SEASON_LOAD_UNSUPPORTED) ? STR_SEASON_SAVE_INCOMPATIBLE : STR_SEASON_LOAD_FAILED;
            const char* label = i18n_get(lang, caption);
            print_text_2d_rgba(
                label, (unsigned int)strlen(label), r.x + 36.0f, r.y + 38.0f, label_text, tr, tg, tb, 0.75f
            );
        } else {
            ui_draw_kit_swatch((UiRect){r.x + 28.0f, r.y + 28.0f, 36.0f, 56.0f}, &info->user_club_kit);
            print_text_2d_rgba(
                info->user_club_name, (unsigned int)strlen(info->user_club_name), r.x + 86.0f, r.y + 20.0f,
                ui_text_unchecked(34.0f), tr, tg, tb, 1.0f
            );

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
            print_text_2d_rgba(
                detail, (unsigned int)strlen(detail), r.x + 86.0f, r.y + 62.0f, detail_text, tr, tg, tb, 0.85f
            );
        }

        const int armed = (state->confirm_delete == i);
        const char* del_label = i18n_get(lang, armed ? STR_CLUBS_CONFIRM_DELETE : STR_SEASON_DELETE);
        ui_draw_button(
            season_delete_rect(state, i), del_label, detail_text, armed ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
            state->focus == i * 2 + 1, state->write_status != WRITE_PENDING, vp_pointer
        );
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 18.0f, &state->scroll, pointer);

    if (state->load_failed || state->write_status != WRITE_COMPLETE) {
        StringId message = state->load_failed                     ? STR_SEASON_LOAD_FAILED
                           : state->write_status == WRITE_PENDING ? STR_SAVING
                                                                  : STR_SEASON_SAVE_FAILED;
        draw_text_2d(i18n_get(lang, message), VIRTUAL_WIDTH * 0.5f, 994.0f, label_text, TEXT_ALIGN_CENTER);
    }
}
