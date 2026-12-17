#include "season_slots_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "platform.h"
#include "season_hub_menu.h"
#include "i18n.h"
#include "ui_layout.h"

static UiRect slot_card_rect(int idx)
{
    const float w = 1180.0f;
    const float h = 112.0f;
    return (UiRect){((float)VIRTUAL_WIDTH - w) * 0.5f, 206.0f + (float)idx * 130.0f, w, h};
}

static void scan_season_save_slots(SeasonSlotsState* state)
{
    for (int i = 0; i < SEASON_SLOT_COUNT; i++) {
        memset(&state->info[i], 0, sizeof(state->info[i]));
        SeasonSaveSlotInfo* info = &state->info[i];
        info->status = SEASON_LOAD_INVALID;
        char path[PATH_MAX];
        if (platform_get_save_path(path, sizeof(path), i) != 0) continue;
        Season* s = season_load(path, &info->status);
        if (!s) continue;

        info->has_regular_season = s->config.has_regular_season;
        info->phase = s->phase;
        info->current_round = s->current_round;
        info->num_regular_rounds = s->num_regular_rounds;
        info->playoff_step = s->playoff_round_step;
        if (s->user_club >= 0 && s->user_club < s->num_clubs) {
            snprintf(info->user_club_name, sizeof(info->user_club_name), "%s", s->clubs[s->user_club].name);
            info->user_club_kit = s->clubs[s->user_club].kit;
        }
        if (s->gold_club >= 0 && s->gold_club < s->num_clubs) {
            snprintf(info->champion_name, sizeof(info->champion_name), "%s", s->clubs[s->gold_club].name);
        }
        season_destroy(s);
    }
}

static int save_season_to_slot(const Season* season, int slot)
{
    if (!season) return 1;
    if (platform_ensure_save_dir() != 0) return 1;
    char path[PATH_MAX];
    if (platform_get_save_path(path, sizeof(path), slot) != 0) return 1;
    if (season_save(season, path) != 0) return 1;
    platform_sync_saves();
    return 0;
}

static int load_season_from_slot(Season** season_ref, int slot)
{
    char path[PATH_MAX];
    if (platform_get_save_path(path, sizeof(path), slot) != 0) return 1;
    Season* loaded = season_load(path, NULL);
    if (!loaded) return 1;
    season_destroy((*season_ref));
    (*season_ref) = loaded;
    return 0;
}

void enter_season_slots(SeasonSlotsState* state)
{
    scan_season_save_slots(state);
    state->focus = 0;
    state->failed = 0;
}

static void slots_focus_items(const SeasonSlotsState* state, int is_save, UiFocusItem items[SEASON_SLOT_COUNT])
{
    for (int i = 0; i < SEASON_SLOT_COUNT; i++) {
        items[i] = (UiFocusItem){slot_card_rect(i), is_save || state->info[i].status == SEASON_LOAD_OK};
    }
}

// Saving writes the season under way into the chosen slot; loading replaces it with the slot's season.
static ScreenResult slots_activate(SeasonSlotsState* state, int is_save, int slot, Season** season_ref)
{
    if (is_save) {
        state->failed = (save_season_to_slot(*season_ref, slot) != 0);
        return state->failed ? SCREEN_STAY : SCREEN_DONE;
    }
    state->failed = load_season_from_slot(season_ref, slot);
    if (state->failed) scan_season_save_slots(state);
    return state->failed ? SCREEN_STAY : SCREEN_DONE;
}

ScreenResult update_season_slots(
    SeasonSlotsState* state, int is_save, Season** season_ref, const KeyStates* keyStates, const PointerState* pointer
)
{
    UiFocusItem items[SEASON_SLOT_COUNT];
    slots_focus_items(state, is_save, items);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;
    const int chosen = ui_focus_chosen(items, SEASON_SLOT_COUNT, pointer, &nav, &state->focus);
    if (chosen >= 0) return slots_activate(state, is_save, chosen, season_ref);
    state->focus = ui_focus_neighbor(items, SEASON_SLOT_COUNT, state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_season_slots(const SeasonSlotsState* state, int is_save, const PointerState* pointer)
{
    draw_text_2d(
        i18n_get(is_save ? STR_SEASON_SAVE_TITLE : STR_SEASON_LOAD_TITLE), VIRTUAL_WIDTH * 0.5f, 70.0f, 68.0f,
        TEXT_ALIGN_CENTER
    );

    for (int i = 0; i < SEASON_SLOT_COUNT; i++) {
        UiRect r = slot_card_rect(i);
        const SeasonSaveSlotInfo* info = &state->info[i];
        int enabled = is_save || info->status == SEASON_LOAD_OK;
        UiButtonResult st = ui_button_interact(r, pointer, enabled);
        int light = ui_draw_row_bg(r, state->focus == i, 0, st.hovered, st.pressed, !enabled);
        float tr = light ? 0.96f : 0.08f;
        float tg = light ? 0.99f : 0.12f;
        float tb = light ? 0.86f : 0.05f;

        char slot_num[8];
        snprintf(slot_num, sizeof(slot_num), "%d.", i + 1);
        print_text_2d_rgba(slot_num, (unsigned int)strlen(slot_num), r.x + 28.0f, r.y + 38.0f, 34.0f, tr, tg, tb, 1.0f);

        if (info->status != SEASON_LOAD_OK) {
            const char* label = i18n_get(
                info->status == SEASON_LOAD_MISSING       ? STR_SEASON_EMPTY_SLOT
                : info->status == SEASON_LOAD_UNSUPPORTED ? STR_SEASON_SAVE_INCOMPATIBLE
                                                          : STR_SEASON_LOAD_FAILED
            );
            print_text_2d_rgba(label, (unsigned int)strlen(label), r.x + 110.0f, r.y + 38.0f, 32.0f, tr, tg, tb, 0.70f);
        } else {
            ui_draw_kit_swatch((UiRect){r.x + 96.0f, r.y + 28.0f, 36.0f, 56.0f}, &info->user_club_kit);
            print_text_2d_rgba(
                info->user_club_name, (unsigned int)strlen(info->user_club_name), r.x + 154.0f, r.y + 20.0f, 34.0f, tr,
                tg, tb, 1.0f
            );

            char detail[128];
            if (info->phase == SEASON_PHASE_FINISHED) {
                snprintf(detail, sizeof(detail), i18n_get(STR_SEASON_SLOT_DONE_FMT), info->champion_name);
            } else if (info->phase == SEASON_PHASE_REGULAR) {
                snprintf(
                    detail, sizeof(detail), i18n_get(STR_SEASON_SLOT_REG_FMT), info->current_round + 1,
                    info->num_regular_rounds
                );
            } else {
                snprintf(
                    detail, sizeof(detail), i18n_get(STR_SEASON_SLOT_PO_FMT),
                    season_playoff_step_name(info->playoff_step)
                );
            }
            print_text_2d_rgba(
                detail, (unsigned int)strlen(detail), r.x + 154.0f, r.y + 62.0f, 25.0f, tr, tg, tb, 0.85f
            );
        }
    }

    if (state->failed) {
        draw_text_2d(
            i18n_get(is_save ? STR_SEASON_SAVE_FAILED : STR_SEASON_LOAD_FAILED), VIRTUAL_WIDTH * 0.5f, 896.0f, 32.0f,
            TEXT_ALIGN_CENTER
        );
    }
}
