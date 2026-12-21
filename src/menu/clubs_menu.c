#include "clubs_menu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "display.h"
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

#define CLUBS_PALETTE_COUNT 18
#define CLUBS_PALETTE_COLS 6

// Roster tab: each player row offers its name, five speed pips, five power pips, and the two reorder arrows.
enum {
    ROSTER_COL_NAME = 0,
    ROSTER_COL_SPEED = 1,
    ROSTER_COL_POWER = 6,
    ROSTER_COL_UP = 11,
    ROSTER_COL_DOWN = 12,
    ROSTER_COLS = 13,
    ROSTER_ROWS = PLAYERS_IN_TEAM + JOKER_COUNT,
};

// The editor's focus table: one entry per control a pointer can press, so arrows and Action 1 reach the same
// set. Entries of the tab not shown are disabled. The club list chooses which club the workspace edits, and
// Up/Down move that choice, so nothing sits above or below the list: every action on the chosen club,
// copying and deleting it included, lives in its workspace, where the arrows reach it without changing it.
enum {
    CLUBS_FOCUS_LIST = 0,
    CLUBS_FOCUS_EXPORT,
    CLUBS_FOCUS_IMPORT,
    CLUBS_FOCUS_RESET,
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
    CLUBS_FOCUS_RETRY = CLUBS_FOCUS_ROSTER + ROSTER_ROWS * ROSTER_COLS,
    CLUBS_FOCUS_COUNT,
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

static UiRect clubs_export_rect(void)
{
    return (UiRect){1088.0f, 36.0f, 160.0f, 62.0f};
}

static UiRect clubs_import_rect(void)
{
    return (UiRect){1260.0f, 36.0f, 160.0f, 62.0f};
}

static UiRect clubs_reset_rect(void)
{
    return (UiRect){1432.0f, 36.0f, 344.0f, 62.0f};
}

static UiRect clubs_retry_rect(void)
{
    return (UiRect){652.0f, 36.0f, 204.0f, 62.0f};
}

static UiRect clubs_left_panel_rect(void)
{
    return (UiRect){84.0f, 132.0f, 540.0f, 848.0f};
}

static UiScrollListSpec clubs_list_spec(int num_teams)
{
    UiRect p = clubs_left_panel_rect();
    return (UiScrollListSpec){
        .viewport = {p.x + 18.0f, p.y + 18.0f, p.w - 36.0f, p.h - 36.0f},
        .item_count = num_teams,
        .row_height = 56.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiTabStripSpec clubs_tab_spec(void)
{
    return (UiTabStripSpec){
        .bounds = {652.0f, 132.0f, 1184.0f, 58.0f},
        .count = 2,
        .gap = 12.0f,
    };
}

static UiRect clubs_workspace_rect(void)
{
    return (UiRect){652.0f, 204.0f, 1184.0f, 776.0f};
}

static UiRect clubs_name_field_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 28.0f, w.y + 62.0f, 540.0f, 58.0f};
}

static UiRect clubs_copy_btn_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 600.0f, w.y + 62.0f, 264.0f, 58.0f};
}

static UiRect clubs_delete_btn_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 880.0f, w.y + 62.0f, 264.0f, 58.0f};
}

static UiRect clubs_pattern_pill_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 28.0f + (float)idx * 172.0f, w.y + 186.0f, 160.0f, 50.0f};
}

static UiRect clubs_pants_stripe_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 28.0f, w.y + 248.0f, 290.0f, 46.0f};
}

static UiRect clubs_random_colors_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 332.0f, w.y + 248.0f, 228.0f, 46.0f};
}

static UiRect clubs_part_pill_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    int row = idx / 3;
    int col = idx % 3;
    return (UiRect){w.x + 28.0f + (float)col * 228.0f, w.y + 342.0f + (float)row * 56.0f, 214.0f, 48.0f};
}

static UiRect clubs_swatch_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    int row = idx / CLUBS_PALETTE_COLS;
    int col = idx % CLUBS_PALETTE_COLS;
    return (UiRect){w.x + 28.0f + (float)col * 114.0f, w.y + 492.0f + (float)row * 82.0f, 98.0f, 68.0f};
}

static UiRect clubs_preview_card_rect(void)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 748.0f, w.y + 148.0f, 408.0f, 594.0f};
}

static UiRect clubs_kit_choice_rect(int index)
{
    UiRect card = clubs_preview_card_rect();
    return (UiRect){card.x + 12.0f, card.y + 12.0f + (float)index * 270.0f, card.w - 24.0f, 256.0f};
}

static UiRect clubs_roster_row_rect(int idx)
{
    UiRect w = clubs_workspace_rect();
    return (UiRect){w.x + 24.0f, w.y + 66.0f + (float)idx * 57.0f, w.w - 48.0f, 51.0f};
}

static UiRect clubs_roster_name_rect(int idx)
{
    UiRect r = clubs_roster_row_rect(idx);
    return (UiRect){r.x + 58.0f, r.y + 5.0f, 360.0f, r.h - 10.0f};
}

static UiRect clubs_roster_pip_rect(int row_idx, int is_power, int val_1_to_5)
{
    UiRect r = clubs_roster_row_rect(row_idx);
    float base_x = is_power ? (r.x + 724.0f) : (r.x + 448.0f);
    return (UiRect){base_x + (float)(val_1_to_5 - 1) * 48.0f, r.y + 9.0f, 42.0f, r.h - 18.0f};
}

static UiRect clubs_roster_move_rect(int row_idx, int down)
{
    UiRect r = clubs_roster_row_rect(row_idx);
    float x = down ? (r.x + r.w - 52.0f) : (r.x + r.w - 102.0f);
    return (UiRect){x, r.y + 7.0f, 44.0f, r.h - 14.0f};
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

// Where a club's record belongs, noted so the screen can follow its save. 0 on success.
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
    state->focus = CLUBS_FOCUS_LIST;
    memset(&state->club_scroll, 0, sizeof(state->club_scroll));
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
        state->write_status = WRITE_FAILED;
        return;
    }
    int written = snprintf(tmp_path, sizeof(tmp_path), "%s/.export_tmp.xml", dir);
    if (written < 0 || (size_t)written >= sizeof(tmp_path) || club_save_file(club, tmp_path) != 0) {
        remove(tmp_path);
        state->write_status = WRITE_FAILED;
        return;
    }

    FILE* fp = fopen(tmp_path, "rb");
    if (!fp) {
        remove(tmp_path);
        state->write_status = WRITE_FAILED;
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
        state->write_status = WRITE_FAILED;
        return;
    }
    buf[nread] = '\0';

    char filename[64];
    format_club_export_filename(club, filename, sizeof(filename));

    char exported_path[PATH_MAX];
    int rc = platform_export_file(filename, buf, nread, exported_path, sizeof(exported_path));
    free(buf);
    if (rc == 0) {
        clubs_set_status(state, STR_CLUBS_EXPORTED_FMT, exported_path);
    } else {
        state->write_status = WRITE_FAILED;
    }
}

static void select_club(ClubsMenuState* state, int club_index);

static int apply_imported_club(ClubsMenuState* state, TeamCatalog* catalog, TeamData* incoming)
{
    const int idx = team_catalog_upsert(catalog, incoming);
    if (idx < 0) {
        team_data_free_single(incoming);
        return -1;
    }
    persist_club(&catalog->teams[idx], idx, state);
    select_club(state, idx);
    UiScrollListSpec updated_spec = clubs_list_spec(catalog->count);
    ui_scroll_list_ensure_visible(&state->club_scroll, &updated_spec, idx);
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

static UiRect clubs_import_modal_rect(void)
{
    return (UiRect){460.0f, 180.0f, 1000.0f, 720.0f};
}

static UiScrollListSpec clubs_import_list_spec(int count)
{
    const UiRect m = clubs_import_modal_rect();
    return (UiScrollListSpec){
        .viewport = {m.x + 36.0f, m.y + 150.0f, m.w - 72.0f, 444.0f},
        .item_count = count,
        .row_height = 58.0f,
        .row_gap = 6.0f,
        .scrollbar_w = 16.0f,
    };
}

static UiRect clubs_import_btn_rect(int idx)
{
    const UiRect m = clubs_import_modal_rect();
    const float y = m.y + m.h - 92.0f;
    if (idx == 0) return (UiRect){m.x + 36.0f, y, 260.0f, 62.0f};
    if (idx == 1) return (UiRect){m.x + 314.0f, y, 220.0f, 62.0f};
    return (UiRect){m.x + m.w - 256.0f, y, 220.0f, 62.0f};
}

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

static void clubs_import_selected_file(ClubsMenuState* state, TeamCatalog* catalog)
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
    if (club_load_file(path, &incoming) == 0 && apply_imported_club(state, catalog, &incoming) >= 0) {
        state->import_open = 0;
    } else {
        clubs_set_status(state, STR_CLUBS_IMPORT_FAILED, NULL);
    }
}

static void import_clubs_action(ClubsMenuState* state, TeamCatalog* catalog)
{
    (void)catalog;
    int rc = platform_request_import_club();
    if (rc == 0) {
        state->awaiting_import = 1;
        return;
    }
    clubs_import_scan(state);
    state->import_open = 1;
    state->import_focus = (state->import_count > 0) ? IMPORT_FOCUS_LIST : IMPORT_FOCUS_REFRESH;
}

static void
update_import_modal(ClubsMenuState* state, TeamCatalog* catalog, const UiNav* nav, const PointerState* pointer)
{
    if (nav->back) {
        state->import_open = 0;
        return;
    }
    const UiScrollListSpec spec = clubs_import_list_spec(state->import_count);
    if (state->import_count > 0) {
        const UiScrollListResult res = ui_scroll_list_update(&state->import_scroll, &spec, pointer);
        if (res.took_click) {
            if (res.clicked_index >= 0 && res.clicked_index < state->import_count) {
                state->import_selected = res.clicked_index;
            }
            state->import_focus = IMPORT_FOCUS_LIST;
            return;
        }
    }

    UiFocusItem items[IMPORT_FOCUS_COUNT] = {
        [IMPORT_FOCUS_LIST] = {spec.viewport, state->import_count > 0},
        [IMPORT_FOCUS_IMPORT] = {clubs_import_btn_rect(0), state->import_count > 0},
        [IMPORT_FOCUS_REFRESH] = {clubs_import_btn_rect(1), 1},
        [IMPORT_FOCUS_CLOSE] = {clubs_import_btn_rect(2), 1},
    };
    const int chosen = ui_focus_chosen(items, IMPORT_FOCUS_COUNT, pointer, nav, &state->import_focus);
    if (chosen == IMPORT_FOCUS_LIST || chosen == IMPORT_FOCUS_IMPORT) {
        clubs_import_selected_file(state, catalog);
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
    if (pointer && pointer->active && pointer->clicked &&
        !ui_rect_contains(clubs_import_modal_rect(), pointer->x, pointer->y)) {
        state->import_open = 0;
        return;
    }

    const UiDir dir = ui_nav_dir(nav);
    if (state->import_focus == IMPORT_FOCUS_LIST && ui_list_step(&state->import_selected, state->import_count, dir)) {
        ui_scroll_list_ensure_visible(&state->import_scroll, &spec, state->import_selected);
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

    // Trim leading/trailing spaces before committing; ignore empty strings safely.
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

static int roster_focus_id(int row, int col)
{
    return CLUBS_FOCUS_ROSTER + row * ROSTER_COLS + col;
}

static UiRect roster_focus_rect(int row, int col)
{
    if (col == ROSTER_COL_NAME) return clubs_roster_name_rect(row);
    if (col == ROSTER_COL_UP) return clubs_roster_move_rect(row, 0);
    if (col == ROSTER_COL_DOWN) return clubs_roster_move_rect(row, 1);
    if (col >= ROSTER_COL_POWER) return clubs_roster_pip_rect(row, 1, col - ROSTER_COL_POWER + 1);
    return clubs_roster_pip_rect(row, 0, col - ROSTER_COL_SPEED + 1);
}

static int club_player_count(const TeamData* club)
{
    int pcount = club->num_players;
    return (pcount > PLAYERS_IN_TEAM + JOKER_COUNT) ? PLAYERS_IN_TEAM + JOKER_COUNT : pcount;
}

static void clubs_focus_items(
    const ClubsMenuState* state, const TeamData* club, int num_teams, const UiScrollListSpec* list_spec,
    UiFocusItem items[CLUBS_FOCUS_COUNT]
)
{
    const UiTabStripSpec tabs = clubs_tab_spec();
    const int kit = (state->active_tab == 0);
    const int pcount = club_player_count(club);

    items[CLUBS_FOCUS_LIST] = (UiFocusItem){list_spec->viewport, 1};
    items[CLUBS_FOCUS_EXPORT] = (UiFocusItem){clubs_export_rect(), 1};
    items[CLUBS_FOCUS_IMPORT] = (UiFocusItem){clubs_import_rect(), 1};
    items[CLUBS_FOCUS_RESET] = (UiFocusItem){clubs_reset_rect(), 1};
    items[CLUBS_FOCUS_RETRY] = (UiFocusItem){clubs_retry_rect(), state->write_status == WRITE_FAILED};
    items[CLUBS_FOCUS_TABS] = (UiFocusItem){tabs.bounds, 1};
    items[CLUBS_FOCUS_NAME] = (UiFocusItem){clubs_name_field_rect(), kit};
    items[CLUBS_FOCUS_COPY] = (UiFocusItem){clubs_copy_btn_rect(), kit && num_teams < MAX_LOADED_TEAMS};
    items[CLUBS_FOCUS_DELETE] = (UiFocusItem){clubs_delete_btn_rect(), kit && num_teams > 2};
    for (int i = 0; i < 2; i++) {
        items[CLUBS_FOCUS_KIT + i] = (UiFocusItem){clubs_kit_choice_rect(i), kit};
    }
    for (int p = 0; p < 4; p++) {
        items[CLUBS_FOCUS_PATTERN + p] = (UiFocusItem){clubs_pattern_pill_rect(p), kit};
    }
    items[CLUBS_FOCUS_PANTS_STRIPE] = (UiFocusItem){clubs_pants_stripe_rect(), kit};
    items[CLUBS_FOCUS_RANDOM_COLORS] = (UiFocusItem){clubs_random_colors_rect(), kit};
    for (int part = 0; part < 6; part++) {
        items[CLUBS_FOCUS_PART + part] = (UiFocusItem){clubs_part_pill_rect(part), kit};
    }
    for (int c = 0; c < CLUBS_PALETTE_COUNT; c++) {
        items[CLUBS_FOCUS_SWATCH + c] = (UiFocusItem){clubs_swatch_rect(c), kit};
    }
    for (int row = 0; row < ROSTER_ROWS; row++) {
        for (int col = 0; col < ROSTER_COLS; col++) {
            int enabled = !kit && row < pcount;
            if (col == ROSTER_COL_UP) enabled = enabled && row > 0;
            if (col == ROSTER_COL_DOWN) enabled = enabled && row + 1 < pcount;
            items[roster_focus_id(row, col)] = (UiFocusItem){roster_focus_rect(row, col), enabled};
        }
    }
}

static void select_club(ClubsMenuState* state, int club_index)
{
    state->selected_club = club_index;
    state->confirm_delete = 0;
    state->confirm_reset = 0;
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

// One editor control acted on — by a click, or by Action 1 on the focused control.
static void clubs_activate(ClubsMenuState* state, TeamCatalog* catalog, int id)
{
    TeamData* club = &catalog->teams[state->selected_club];
    TeamKit* kit = state->active_kit == 0 ? &club->kit : &club->alternate_kit;
    if (id != CLUBS_FOCUS_DELETE) state->confirm_delete = 0;
    if (id != CLUBS_FOCUS_RESET) state->confirm_reset = 0;

    if (id == CLUBS_FOCUS_LIST) {
        // The club is chosen by moving through the list; confirming it steps into its workspace.
        state->focus = (state->active_tab == 0) ? CLUBS_FOCUS_NAME : roster_focus_id(state->selected_player, 0);
    } else if (id == CLUBS_FOCUS_EXPORT) {
        export_selected_club(state, club);
    } else if (id == CLUBS_FOCUS_IMPORT) {
        import_clubs_action(state, catalog);
    } else if (id == CLUBS_FOCUS_COPY) {
        if (catalog->count >= MAX_LOADED_TEAMS) return;
        int added = team_catalog_add_clone(catalog, state->selected_club);
        if (added >= 0) {
            select_club(state, added);
            UiScrollListSpec updated_spec = clubs_list_spec(catalog->count);
            ui_scroll_list_ensure_visible(&state->club_scroll, &updated_spec, added);
            persist_club(&catalog->teams[added], added, state);
            // The copy is the club now chosen; its name is what a player changes first.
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
            // Focus leaves Delete, so a second press can never take the next club with it.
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
            state->focus = CLUBS_FOCUS_RESET;
        } else {
            int idx = (state->pending_club_index >= 0 && state->pending_club_index < catalog->count)
                          ? state->pending_club_index
                          : state->selected_club;
            persist_club(&catalog->teams[idx], idx, state);
            state->focus = CLUBS_FOCUS_RESET;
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
        if (state->kit_part == 1) {
            kit->collar = color;
        }
        club->is_custom = 1;
        persist_club(club, state->selected_club, state);
    } else if (id >= CLUBS_FOCUS_ROSTER && id < CLUBS_FOCUS_RETRY) {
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
            // Focus follows the player; at the roster's end it lands on the arrow that still moves them.
            int follow = col;
            if (to == 0) follow = ROSTER_COL_DOWN;
            if (to + 1 == pcount) follow = ROSTER_COL_UP;
            state->focus = roster_focus_id(to, follow);
        } else if (col >= ROSTER_COL_POWER) {
            club->players[row].power = col - ROSTER_COL_POWER + 1;
            club->is_custom = 1;
        } else {
            club->players[row].speed = col - ROSTER_COL_SPEED + 1;
            club->is_custom = 1;
        }
        persist_club(club, state->selected_club, state);
    }
}

static void update_text_edit(
    ClubsMenuState* state, TeamCatalog* catalog, const UiNav* nav, const PointerState* pointer, const RawInputState* raw
)
{
    if (nav->back || (raw && raw->cancel_pressed)) {
        state->editing_target = 0;
        return;
    }

    UiKeyboard* kb = &state->keyboard;
    UiNav edit_nav = *nav;
    if (raw) {
        // Physical letters (including WASD) type. Only physical arrows move between keys.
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

    UiFocusItem keys[UI_KEYBOARD_KEY_COUNT];
    ui_keyboard_focus_items(keys);
    const int pressed = ui_focus_chosen(keys, UI_KEYBOARD_KEY_COUNT, pointer, &edit_nav, &kb->focus);
    if (pressed < 0) {
        if (pointer && pointer->active && pointer->clicked &&
            !ui_rect_contains(ui_keyboard_rect(), pointer->x, pointer->y)) {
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

// Back steps out one layer at a time: an armed Delete or Reset, then the chosen club's workspace (back to its
// list), then the screen.
static ScreenResult clubs_back(ClubsMenuState* state)
{
    if (state->confirm_delete || state->confirm_reset) {
        state->confirm_delete = 0;
        state->confirm_reset = 0;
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
    const RawInputState* raw
)
{
    if (!state || !catalog || !keyStates) return SCREEN_BACK;
    if (state->write_status == WRITE_PENDING) {
        state->write_status =
            (state->last_saved_path[0] != '\0') ? platform_file_status(state->last_saved_path) : WRITE_FAILED;
        if (state->resetting && state->write_status == WRITE_COMPLETE) finish_catalog_reset(state, catalog);
        return SCREEN_STAY;
    } else if (state->saved_flash > 0) {
        state->saved_flash--;
    }
    if (state->status_flash > 0) state->status_flash--;

    if (state->awaiting_import) {
        static char picked[65536]; // a club file is a few kilobytes; one cut short here does not parse
        TeamData incoming;
        const int take = platform_take_imported_club(picked, sizeof(picked));
        if (take > 0) {
            state->awaiting_import = 0;
            if (club_parse_xml_string(picked, &incoming) == 0) {
                apply_imported_club(state, catalog, &incoming);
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

    // An open name field or desktop import picker is the innermost layer.
    if (state->editing_target != 0) {
        update_text_edit(state, catalog, &nav, pointer, raw);
        return SCREEN_STAY;
    }
    if (state->import_open) {
        update_import_modal(state, catalog, &nav, pointer);
        return SCREEN_STAY;
    }
    if (nav.back) return clubs_back(state);

    // A click inside the club list is the list's own: a row chooses that club.
    const UiScrollListSpec list_spec = clubs_list_spec(catalog->count);
    const UiScrollListResult list_res = ui_scroll_list_update(&state->club_scroll, &list_spec, pointer);
    if (list_res.took_click) {
        if (list_res.clicked_index >= 0 && list_res.clicked_index < catalog->count) {
            select_club(state, list_res.clicked_index);
        }
        state->focus = CLUBS_FOCUS_LIST;
        return SCREEN_STAY;
    }

    // A click on a tab is the strip's own: it shows that tab.
    const UiTabStripSpec tabs = clubs_tab_spec();
    const int clicked_tab = ui_tab_strip_update(&tabs, pointer);
    if (clicked_tab >= 0) {
        state->active_tab = clicked_tab;
        state->focus = CLUBS_FOCUS_TABS;
        state->confirm_delete = 0;
        state->confirm_reset = 0;
        return SCREEN_STAY;
    }

    UiFocusItem items[CLUBS_FOCUS_COUNT];
    clubs_focus_items(state, &catalog->teams[state->selected_club], catalog->count, &list_spec, items);
    const int chosen = ui_focus_chosen(items, CLUBS_FOCUS_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) {
        clubs_activate(state, catalog, chosen);
        return SCREEN_STAY;
    }

    const UiDir dir = ui_nav_dir(&nav);
    if (nav.prev_tab || nav.next_tab) {
        // The tab keys turn the tab from anywhere; in the workspace, focus goes with them to the strip.
        ui_tabs_step(&state->active_tab, 2, nav.next_tab ? UI_DIR_RIGHT : UI_DIR_LEFT);
        if (state->focus != CLUBS_FOCUS_LIST) state->focus = CLUBS_FOCUS_TABS;
    } else if (state->focus == CLUBS_FOCUS_LIST && ui_list_step(&state->selected_club, catalog->count, dir)) {
        select_club(state, state->selected_club);
        ui_scroll_list_ensure_visible(&state->club_scroll, &list_spec, state->selected_club);
    } else if (state->focus == CLUBS_FOCUS_TABS && ui_tabs_step(&state->active_tab, 2, dir)) {
        // The strip turned to the other tab.
    } else {
        state->focus = ui_focus_neighbor(items, CLUBS_FOCUS_COUNT, state->focus, dir);
    }
    return SCREEN_STAY;
}

static void draw_kit_figure(UiRect area, const TeamKit* kit)
{
    const float cx = area.x + area.w * 0.5f;
    const float scale = area.h / 260.0f;

    // Helmet
    UiRect helmet = {cx - 26.0f * scale, area.y + 8.0f * scale, 52.0f * scale, 34.0f * scale};
    render_draw_rect_2d(
        helmet.x, helmet.y, helmet.w, helmet.h, kit->helmet.r / 255.0f, kit->helmet.g / 255.0f, kit->helmet.b / 255.0f,
        1.0f
    );
    ui_draw_border_2d(helmet, 2.0f, 0.08f, 0.10f, 0.06f, 0.85f);

    // Collar
    UiRect collar = {cx - 20.0f * scale, area.y + 46.0f * scale, 40.0f * scale, 12.0f * scale};
    render_draw_rect_2d(
        collar.x, collar.y, collar.w, collar.h, kit->collar.r / 255.0f, kit->collar.g / 255.0f, kit->collar.b / 255.0f,
        1.0f
    );
    ui_draw_border_2d(collar, 1.5f, 0.08f, 0.10f, 0.06f, 0.75f);

    // Sleeves (left and right)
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

    // Jersey torso + pattern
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

    // Pants (left + right legs, side panels, optional pinstripes)
    UiRect pl = {cx - 46.0f * scale, area.y + 158.0f * scale, 42.0f * scale, 92.0f * scale};
    UiRect pr = {cx + 4.0f * scale, area.y + 158.0f * scale, 42.0f * scale, 92.0f * scale};
    render_draw_rect_2d(
        pl.x, pl.y, pl.w, pl.h, kit->pants.r / 255.0f, kit->pants.g / 255.0f, kit->pants.b / 255.0f, 1.0f
    );
    render_draw_rect_2d(
        pr.x, pr.y, pr.w, pr.h, kit->pants.r / 255.0f, kit->pants.g / 255.0f, kit->pants.b / 255.0f, 1.0f
    );
    // Side panels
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

static void
draw_kit_picker(const ClubsMenuState* state, const TeamData* club, const PointerState* pointer, Language lang)
{
    UiRect card = clubs_preview_card_rect();
    ui_draw_panel(card);
    const StringId labels[] = {STR_CLUBS_PREVIEW_PRIMARY, STR_CLUBS_PREVIEW_ALTERNATE};
    const TeamKit* kits[] = {&club->kit, &club->alternate_kit};
    for (int i = 0; i < 2; i++) {
        UiRect r = clubs_kit_choice_rect(i);
        UiRect label = {r.x, r.y, r.w, 44.0f};
        UiButtonResult st = ui_button_interact(r, pointer, 1);
        ui_draw_row_bg(r, NULL, 0, 0, 0, 0, 0);
        ui_draw_row_bg(label, NULL, 0, state->active_kit == i, st.hovered, 0, 0);
        draw_text_2d(
            i18n_get(lang, labels[i]), r.x + r.w * 0.5f, r.y + 12.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_CENTER
        );
        draw_kit_figure((UiRect){r.x, r.y + 50.0f, r.w, 194.0f}, kits[i]);
        if (state->focus == CLUBS_FOCUS_KIT + i) ui_draw_focus_ring(r);
    }
    if (kit_colors_clash(kits[0], kits[1])) {
        draw_text_2d_fit(
            i18n_get(lang, STR_CLUBS_KIT_CLASH), card.x + card.w * 0.5f, card.y + 554.0f, card.w - 32.0f,
            ui_text_unchecked(22.0f), TEXT_ALIGN_CENTER
        );
    }
}

static void draw_clubs_kit_tab(
    const ClubsMenuState* state, const TeamData* club, int num_teams, const PointerState* pointer, Language lang
)
{
    UiRect w = clubs_workspace_rect();
    const TeamKit* kit = state->active_kit == 0 ? &club->kit : &club->alternate_kit;

    // Club name label + editable input box + team averages
    draw_text_2d(
        i18n_get(lang, STR_CLUBS_NAME_LABEL), w.x + 28.0f, w.y + 24.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT
    );
    UiRect name_box = clubs_name_field_rect();

    render_draw_rect_2d(name_box.x, name_box.y, name_box.w, name_box.h, 0.96f, 0.99f, 0.90f, 0.96f);
    ui_draw_border_2d(name_box, 2.0f, 0.08f, 0.12f, 0.06f, 0.65f);
    draw_text_2d_fit(
        club->name ? club->name : "", name_box.x + 16.0f, name_box.y + 12.0f, name_box.w - 32.0f,
        ui_text_unchecked(34.0f), TEXT_ALIGN_LEFT
    );
    if (state->focus == CLUBS_FOCUS_NAME) {
        ui_draw_focus_ring(name_box);
    }

    ui_draw_button(
        clubs_copy_btn_rect(), i18n_get(lang, STR_CLUBS_COPY), ui_text_unchecked(26.0f), UI_BTN_NORMAL,
        state->focus == CLUBS_FOCUS_COPY, num_teams < MAX_LOADED_TEAMS, pointer
    );
    const char* del_label =
        state->confirm_delete ? i18n_get(lang, STR_CLUBS_CONFIRM_DELETE) : i18n_get(lang, STR_CLUBS_DELETE);
    ui_draw_button(
        clubs_delete_btn_rect(), del_label, ui_text_unchecked(26.0f),
        state->confirm_delete ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == CLUBS_FOCUS_DELETE, num_teams > 2,
        pointer
    );

    // Pattern pills
    draw_text_2d(
        i18n_get(lang, STR_CLUBS_PATTERN_LABEL), w.x + 28.0f, w.y + 148.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT
    );
    const StringId pat_labels[4] = {
        STR_CLUBS_PAT_SOLID, STR_CLUBS_PAT_PINSTRIPE, STR_CLUBS_PAT_HOOPS, STR_CLUBS_PAT_WIDE
    };
    for (int p = 0; p < 4; p++) {
        UiButtonStyle style = ((int)kit->pattern == p) ? UI_BTN_PRIMARY : UI_BTN_SUBTLE;
        ui_draw_button(
            clubs_pattern_pill_rect(p), i18n_get(lang, pat_labels[p]), ui_text_unchecked(24.0f), style,
            state->focus == CLUBS_FOCUS_PATTERN + p, 1, pointer
        );
    }
    ui_draw_button(
        clubs_pants_stripe_rect(), i18n_get(lang, STR_CLUBS_PANTS_STRIPE), ui_text_unchecked(24.0f),
        kit->pants_pinstripe ? UI_BTN_PRIMARY : UI_BTN_SUBTLE, state->focus == CLUBS_FOCUS_PANTS_STRIPE, 1, pointer
    );
    ui_draw_button(
        clubs_random_colors_rect(), i18n_get(lang, STR_CLUBS_RANDOM_COLORS), ui_text_unchecked(24.0f), UI_BTN_SUBTLE,
        state->focus == CLUBS_FOCUS_RANDOM_COLORS, 1, pointer
    );

    // Kit part pills with live color dot
    const StringId part_labels[6] = {
        STR_CLUBS_PART_JERSEY, STR_CLUBS_PART_STRIPE, STR_CLUBS_PART_SLEEVES,
        STR_CLUBS_PART_PANTS,  STR_CLUBS_PART_PANEL,  STR_CLUBS_PART_HELMET,
    };
    for (int part = 0; part < 6; part++) {
        UiRect pr = clubs_part_pill_rect(part);
        UiButtonStyle style = (state->kit_part == part) ? UI_BTN_PRIMARY : UI_BTN_NORMAL;
        ui_draw_button(
            pr, i18n_get(lang, part_labels[part]), ui_text_unchecked(24.0f), style,
            state->focus == CLUBS_FOCUS_PART + part, 1, pointer
        );
        KitColor c = kit_part_value(kit, part);
        UiRect dot = {pr.x + 10.0f, pr.y + 15.0f, 18.0f, 18.0f};
        render_draw_rect_2d(dot.x, dot.y, dot.w, dot.h, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
        ui_draw_border_2d(dot, 1.5f, 0.08f, 0.12f, 0.05f, 0.85f);
    }

    // 18-color athletic swatch grid
    KitColor active_color = kit_part_value(kit, state->kit_part);
    for (int i = 0; i < CLUBS_PALETTE_COUNT; i++) {
        UiRect sr = clubs_swatch_rect(i);
        KitColor c = CLUBS_PALETTE[i];
        int matches = (c.r == active_color.r && c.g == active_color.g && c.b == active_color.b);
        UiButtonResult st = ui_button_interact(sr, pointer, 1);

        render_draw_rect_2d(sr.x, sr.y, sr.w, sr.h, c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f);
        if (state->focus == CLUBS_FOCUS_SWATCH + i) {
            ui_draw_focus_ring(sr);
        }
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

    draw_kit_picker(state, club, pointer, lang);
}

static void
draw_clubs_roster_tab(const ClubsMenuState* state, const TeamData* club, const PointerState* pointer, Language lang)
{
    UiRect w = clubs_workspace_rect();

    // Column headers
    draw_text_2d(i18n_get(lang, STR_COL_NAME), w.x + 84.0f, w.y + 22.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_COL_SPEED), w.x + 474.0f, w.y + 22.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);
    draw_text_2d(i18n_get(lang, STR_COL_POWER), w.x + 750.0f, w.y + 22.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);

    int pcount = club->num_players;
    if (pcount > PLAYERS_IN_TEAM + JOKER_COUNT) pcount = PLAYERS_IN_TEAM + JOKER_COUNT;

    for (int i = 0; i < pcount; i++) {
        UiRect row = clubs_roster_row_rect(i);
        const int row_focus = state->focus - (CLUBS_FOCUS_ROSTER + i * ROSTER_COLS);
        const int focused = (row_focus >= 0 && row_focus < ROSTER_COLS);
        // The focused control inside the row wears the ring; the row itself only lifts, to show which player.
        ui_draw_row_bg(row, NULL, 0, 0, focused, 0, 0);

        char slot_str[8];
        if (i < PLAYERS_IN_TEAM) {
            snprintf(slot_str, sizeof(slot_str), "%d.", i + 1);
        } else {
            snprintf(slot_str, sizeof(slot_str), "%s%d", i18n_get(lang, STR_JOKER_SHORT), i - PLAYERS_IN_TEAM + 1);
        }
        draw_text_2d(slot_str, row.x + 12.0f, row.y + 11.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT);

        // Editable surname box
        UiRect nb = clubs_roster_name_rect(i);
        int name_col_focus = (row_focus == ROSTER_COL_NAME);
        render_draw_rect_2d(nb.x, nb.y, nb.w, nb.h, 0.96f, 0.99f, 0.90f, name_col_focus ? 0.96f : 0.72f);
        ui_draw_border_2d(nb, name_col_focus ? 2.5f : 1.5f, 0.08f, 0.16f, 0.05f, name_col_focus ? 0.90f : 0.40f);
        const char* name = club->players[i].name;
        draw_text_2d_fit(
            name ? name : "", nb.x + 12.0f, nb.y + 8.0f, nb.w - 24.0f, ui_text_unchecked(26.0f), TEXT_ALIGN_LEFT
        );

        // Speed (emerald) & Power (crimson) interactive 1..5 pips
        for (int is_pwr = 0; is_pwr < 2; is_pwr++) {
            int cur_val = is_pwr ? club->players[i].power : club->players[i].speed;
            for (int v = 1; v <= 5; v++) {
                UiRect pip = clubs_roster_pip_rect(i, is_pwr, v);
                UiButtonResult st = ui_button_interact(pip, pointer, 1);
                int filled = (v <= cur_val);
                if (filled) {
                    if (is_pwr) {
                        render_draw_rect_2d(pip.x, pip.y, pip.w, pip.h, 0.76f, 0.24f, 0.18f, 0.92f);
                    } else {
                        render_draw_rect_2d(pip.x, pip.y, pip.w, pip.h, 0.12f, 0.56f, 0.30f, 0.92f);
                    }
                } else {
                    render_draw_rect_2d(pip.x, pip.y, pip.w, pip.h, 0.88f, 0.93f, 0.78f, st.hovered ? 0.92f : 0.65f);
                }
                ui_draw_border_2d(pip, 1.5f, 0.08f, 0.12f, 0.05f, 0.45f);
                if (row_focus == (is_pwr ? ROSTER_COL_POWER : ROSTER_COL_SPEED) + v - 1) {
                    ui_draw_focus_ring(pip);
                }

                char digit[4];
                snprintf(digit, sizeof(digit), "%d", v);
                float dw = get_text_width_2d(digit, 1u, ui_text_unchecked(22.0f));
                float r = filled ? 0.97f : 0.14f;
                float g = filled ? 0.99f : 0.18f;
                float b = filled ? 0.90f : 0.10f;
                print_text_2d_rgba(
                    digit, 1u, pip.x + (pip.w - dw) * 0.5f, pip.y + (pip.h - 22.0f) * 0.5f, ui_text_unchecked(22.0f), r,
                    g, b, 1.0f
                );
            }
        }

        // Up / Down reorder buttons
        ui_draw_button(
            clubs_roster_move_rect(i, 0), "^", ui_text_unchecked(24.0f), UI_BTN_SUBTLE, row_focus == ROSTER_COL_UP,
            i > 0, pointer
        );
        ui_draw_button(
            clubs_roster_move_rect(i, 1), "v", ui_text_unchecked(22.0f), UI_BTN_SUBTLE, row_focus == ROSTER_COL_DOWN,
            i + 1 < pcount, pointer
        );
    }
}

static void format_display_path(const char* full_path, char* out, size_t out_size)
{
    if (out_size == 0u) return;
    if (full_path == NULL) {
        out[0] = '\0';
        return;
    }
    const char* home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        const size_t hlen = strlen(home);
        if (strncmp(full_path, home, hlen) == 0 && (full_path[hlen] == '/' || full_path[hlen] == '\0')) {
            snprintf(out, out_size, "~%s", full_path + hlen);
            return;
        }
    }
    copy_bounded(out, out_size, full_path);
}

static void draw_import_modal(
    const ClubsMenuState* state, const PointerState* pointer, const ScreenGeometry* screen, Language lang,
    UiTextSize title_text, UiTextSize body_text, UiTextSize small_text
)
{
    ui_draw_veil(screen, 0.58f);
    const UiRect m = clubs_import_modal_rect();
    render_draw_rect_2d(m.x + 8.0f, m.y + 8.0f, m.w, m.h, 0.04f, 0.07f, 0.02f, 0.34f);
    render_draw_rect_2d(m.x, m.y, m.w, m.h, 0.87f, 0.94f, 0.68f, 0.99f);
    ui_draw_border_2d(m, 2.5f, 0.08f, 0.13f, 0.05f, 0.92f);

    draw_text_2d(i18n_get(lang, STR_CLUBS_IMPORT_TITLE), m.x + 36.0f, m.y + 24.0f, title_text, TEXT_ALIGN_LEFT);
    char short_dir[PATH_MAX];
    format_display_path(state->import_dir, short_dir, sizeof(short_dir));
    char folder_line[PATH_MAX + 32];
    snprintf(folder_line, sizeof(folder_line), i18n_get(lang, STR_CLUBS_IMPORT_FOLDER_FMT), short_dir);
    print_text_2d_ellipsized_rgba(
        folder_line, (unsigned int)strlen(folder_line), m.x + 36.0f, m.y + 84.0f, m.w - 72.0f, small_text, 0.08f, 0.13f,
        0.05f, 0.90f
    );
    render_draw_rect_2d(m.x + 36.0f, m.y + 128.0f, m.w - 72.0f, 2.0f, 0.08f, 0.12f, 0.05f, 0.20f);

    const UiScrollListSpec spec = clubs_import_list_spec(state->import_count);
    render_draw_rect_2d(spec.viewport.x, spec.viewport.y, spec.viewport.w, spec.viewport.h, 0.90f, 0.96f, 0.78f, 0.85f);
    ui_draw_border_2d(spec.viewport, 2.0f, 0.08f, 0.12f, 0.05f, 0.50f);

    if (state->import_count <= 0) {
        draw_text_block_2d(
            i18n_get(lang, STR_CLUBS_IMPORT_EMPTY_HINT), spec.viewport.x + 32.0f, spec.viewport.y + 140.0f,
            spec.viewport.w - 64.0f, body_text, 42.0f
        );
    } else {
        const float content_h = ui_scroll_list_content_height(&spec);
        const float content_w = spec.viewport.w - spec.scrollbar_w - 8.0f;
        render_set_scissor_2d(screen, spec.viewport.x, spec.viewport.y, spec.viewport.w, spec.viewport.h);
        for (int i = 0; i < state->import_count; i++) {
            const UiRect row = {
                spec.viewport.x + 8.0f,
                spec.viewport.y + 8.0f + (float)i * (spec.row_height + spec.row_gap) - state->import_scroll.scroll_y,
                content_w - 16.0f,
                spec.row_height,
            };
            if (row.y + row.h < spec.viewport.y || row.y > spec.viewport.y + spec.viewport.h) continue;
            const int selected = (i == state->import_selected);
            const UiButtonResult st = ui_button_interact(row, pointer, 1);
            const int light = ui_draw_row_bg(
                row, NULL, selected && state->import_focus == IMPORT_FOCUS_LIST, selected, st.hovered, st.pressed, 0
            );
            const float tr = light ? 0.95f : 0.06f;
            const float tg = light ? 0.99f : 0.10f;
            const float tb = light ? 0.86f : 0.04f;
            ui_draw_kit_swatch((UiRect){row.x + 14.0f, row.y + 11.0f, 24.0f, 36.0f}, &state->import_items[i].kit);
            const float file_w = 340.0f;
            const float name_x = row.x + 52.0f;
            const float name_w = (row.x + row.w - file_w - 24.0f) - name_x;
            print_text_2d_ellipsized_rgba(
                state->import_items[i].club_name, (unsigned int)strlen(state->import_items[i].club_name), name_x,
                row.y + 14.0f, name_w, body_text, tr, tg, tb, 1.0f
            );
            print_text_2d_ellipsized_rgba(
                state->import_items[i].filename, (unsigned int)strlen(state->import_items[i].filename),
                row.x + row.w - file_w - 14.0f, row.y + 17.0f, file_w, small_text, tr, tg, tb, 0.72f
            );
        }
        render_clear_scissor_2d();
        ui_draw_scrollbar(spec.viewport, content_h, spec.scrollbar_w, &state->import_scroll, pointer);
        if (state->import_focus == IMPORT_FOCUS_LIST) ui_draw_focus_ring(spec.viewport);
    }

    ui_draw_button(
        clubs_import_btn_rect(0), i18n_get(lang, STR_CLUBS_IMPORT), body_text, UI_BTN_PRIMARY,
        state->import_focus == IMPORT_FOCUS_IMPORT, state->import_count > 0, pointer
    );
    ui_draw_button(
        clubs_import_btn_rect(1), i18n_get(lang, STR_CLUBS_IMPORT_REFRESH), body_text, UI_BTN_SUBTLE,
        state->import_focus == IMPORT_FOCUS_REFRESH, 1, pointer
    );
    ui_draw_button(
        clubs_import_btn_rect(2), i18n_get(lang, STR_CLUBS_IMPORT_CLOSE), body_text, UI_BTN_NORMAL,
        state->import_focus == IMPORT_FOCUS_CLOSE, 1, pointer
    );
}

void draw_clubs_menu(
    const ClubsMenuState* state, const TeamData* teams, int num_teams, const PointerState* pointer,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
)
{
    const PointerState* bg_pointer = (state->editing_target != 0 || state->import_open) ? NULL : pointer;
    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    draw_text_2d(
        i18n_get(lang, STR_CLUBS_TITLE), VIRTUAL_WIDTH * 0.5f, 38.0f, ui_text_unchecked(64.0f), TEXT_ALIGN_CENTER
    );

    const UiTextSize header_btn_text = ui_text_unchecked(26.0f);
    ui_draw_button(
        clubs_export_rect(), i18n_get(lang, STR_CLUBS_EXPORT), header_btn_text, UI_BTN_SUBTLE,
        state->focus == CLUBS_FOCUS_EXPORT, state->write_status != WRITE_PENDING, bg_pointer
    );
    ui_draw_button(
        clubs_import_rect(), i18n_get(lang, STR_CLUBS_IMPORT), header_btn_text, UI_BTN_SUBTLE,
        state->focus == CLUBS_FOCUS_IMPORT, state->write_status != WRITE_PENDING, bg_pointer
    );

    const char* reset_label = i18n_get(lang, state->confirm_reset ? STR_CLUBS_CONFIRM_RESET : STR_CLUBS_RESET_EDITS);
    ui_draw_button(
        clubs_reset_rect(), reset_label, header_btn_text, state->confirm_reset ? UI_BTN_PRIMARY : UI_BTN_SUBTLE,
        state->focus == CLUBS_FOCUS_RESET, state->write_status != WRITE_PENDING, bg_pointer
    );

    if (state->write_status == WRITE_FAILED) {
        ui_draw_button(
            clubs_retry_rect(), i18n_get(lang, STR_CLUBS_RETRY_SAVE), ui_text_unchecked(24.0f), UI_BTN_SUBTLE,
            state->focus == CLUBS_FOCUS_RETRY, 1, bg_pointer
        );
    }
    const UiTextSize status_text = ui_text_unchecked(22.0f);
    if (state->status_flash > 0) {
        char msg[256];
        if (state->status_arg[0] != '\0') {
            snprintf(msg, sizeof(msg), i18n_get(lang, state->status_id), state->status_arg);
        } else {
            snprintf(msg, sizeof(msg), "%s", i18n_get(lang, state->status_id));
        }
        draw_text_2d_fit(msg, 1244.0f, 102.0f, 1180.0f, status_text, TEXT_ALIGN_CENTER);
    } else if (state->saved_flash > 0 || state->write_status == WRITE_FAILED) {
        const char* saved = i18n_get(
            lang, state->write_status == WRITE_PENDING  ? STR_SAVING
                  : state->write_status == WRITE_FAILED ? STR_SAVE_FAILED
                                                        : STR_CONTROLS_SAVED
        );
        draw_text_2d_fit(saved, 1836.0f - 240.0f, 102.0f, 480.0f, status_text, TEXT_ALIGN_CENTER);
    }

    // Left club catalog column
    ui_draw_panel(clubs_left_panel_rect());
    if (teams && num_teams > 0) {
        UiScrollListSpec list_spec = clubs_list_spec(num_teams);
        // Still drawn as the design, whose sizes no floor lifts.
        const UiMetrics no_floors = {{0}, 0.0f};
        ui_draw_team_list(&list_spec, &state->club_scroll, teams, state->selected_club, &no_floors, bg_pointer, screen);
        if (state->focus == CLUBS_FOCUS_LIST) {
            ui_draw_focus_ring(list_spec.viewport);
        }
    }

    // Right workspace tabs & active editor panel
    const char* tab_labels[2] = {i18n_get(lang, STR_CLUBS_TAB_KIT), i18n_get(lang, STR_CLUBS_TAB_ROSTER)};
    UiTabStripSpec tabs = clubs_tab_spec();
    const UiTextSize tab_text = ui_text_unchecked(28.0f);
    ui_draw_tab_strip(&tabs, tab_labels, state->active_tab, tab_text, state->focus == CLUBS_FOCUS_TABS, bg_pointer);
    ui_draw_panel(clubs_workspace_rect());

    if (teams && state->selected_club >= 0 && state->selected_club < num_teams) {
        const TeamData* club = &teams[state->selected_club];
        if (state->active_tab == 0) {
            draw_clubs_kit_tab(state, club, num_teams, bg_pointer, lang);
        } else {
            draw_clubs_roster_tab(state, club, bg_pointer, lang);
        }
    }

    if (state->editing_target != 0) {
        ui_draw_keyboard(&state->keyboard, state->edit_buf, pointer, screen, lang);
    } else if (state->import_open) {
        draw_import_modal(state, pointer, screen, lang, ui_text_unchecked(44.0f), tab_text, status_text);
    } else if (state->active_tab == 1) {
        draw_text_2d_fit(
            i18n_get(lang, STR_ROSTER_NAMES_NOTE), VIRTUAL_WIDTH * 0.5f, 1004.0f, 1500.0f, status_text,
            TEXT_ALIGN_CENTER
        );
    }
}
