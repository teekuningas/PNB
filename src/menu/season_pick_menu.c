#include "season_pick_menu.h"

#include <stdio.h>
#include <string.h>
#include "display.h"
#include "font.h"
#include "menu_helpers.h"
#include "ui_draw.h"
#include "rng.h"
#include "i18n.h"
#include "render.h"
#include "ui_layout.h"

static UiRect pick_panel_rect(void)
{
    return (UiRect){120.0f, 148.0f, 1680.0f, 700.0f};
}

#define PICK_COLS 3
#define PICK_CARD_H 74.0f
#define PICK_GAP_X 18.0f
#define PICK_GAP_Y 14.0f

static UiRect pick_grid_viewport(void)
{
    UiRect p = pick_panel_rect();
    return (UiRect){p.x + 28.0f, p.y + 28.0f, p.w - 56.0f, p.h - 56.0f};
}

static float pick_grid_content_height(int count)
{
    int rows = (count + PICK_COLS - 1) / PICK_COLS;
    return (rows > 0) ? (float)rows * (PICK_CARD_H + PICK_GAP_Y) - PICK_GAP_Y : 0.0f;
}

// A club card in the scrollable grid, offset by the grid's scroll.
static UiRect pick_club_card_rect(int idx, float scroll_y)
{
    UiRect vp = pick_grid_viewport();
    int col = idx % PICK_COLS;
    int row = idx / PICK_COLS;
    const float card_w = (vp.w - 24.0f - (PICK_COLS - 1) * PICK_GAP_X) / PICK_COLS;
    return (UiRect){vp.x + (float)col * (card_w + PICK_GAP_X),
                    vp.y + (float)row * (PICK_CARD_H + PICK_GAP_Y) - scroll_y, card_w, PICK_CARD_H};
}

static int pick_card_visible(UiRect card)
{
    UiRect vp = pick_grid_viewport();
    return (card.y >= vp.y - 0.5f && card.y + card.h <= vp.y + vp.h + 0.5f) ? 1 : 0;
}

static UiRect pick_random_btn_rect(void)
{
    return (UiRect){120.0f, 882.0f, 260.0f, 64.0f};
}

static UiRect pick_start_btn_rect(void)
{
    return (UiRect){1380.0f, 882.0f, 420.0f, 64.0f};
}

static int count_picked_clubs(const SeasonPickState* state, int catalog_count)
{
    int n = 0;
    const int cap = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    for (int i = 0; i < cap; i++) {
        if (state->picked[i]) n++;
    }
    return n;
}

// Your club, and a random draw of the rest until the field is full.
static void
draw_random_field(SeasonPickState* state, const SeasonSetupState* setup, int catalog_count, unsigned int* rng_seed)
{
    memset(state->picked, 0, sizeof(state->picked));
    const int cap = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    const int need = season_field_size(&setup->config, cap);
    const int has_user = setup->user_club >= 0 && setup->user_club < cap;
    if (has_user) {
        state->picked[setup->user_club] = 1;
    }

    int pool[MAX_LOADED_TEAMS];
    int pool_n = 0;
    for (int i = 0; i < cap; i++) {
        if (i != setup->user_club) pool[pool_n++] = i;
    }
    if (rng_seed) rng_shuffle(rng_seed, pool, pool_n);
    for (int i = 0; i < pool_n && i < need - has_user; i++) {
        state->picked[pool[i]] = 1;
    }
}

void enter_season_pick(SeasonPickState* state, const SeasonSetupState* setup, int catalog_count, unsigned int* rng_seed)
{
    draw_random_field(state, setup, catalog_count, rng_seed);
    memset(&state->scroll, 0, sizeof(state->scroll));
    const int count = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    // A full field opens with Start focused (cards first, then Random, then Start).
    state->focus = (count_picked_clubs(state, count) == season_field_size(&setup->config, count)) ? count + 1 : 0;
}

static void pick_ensure_visible(SeasonPickState* state, int count)
{
    if (state->focus < 0 || state->focus >= count) return;
    const UiRect vp = pick_grid_viewport();
    const int row = state->focus / PICK_COLS;
    const float top = (float)row * (PICK_CARD_H + PICK_GAP_Y);
    if (top < state->scroll.scroll_y) {
        state->scroll.scroll_y = top;
    } else if (top + PICK_CARD_H > state->scroll.scroll_y + vp.h) {
        state->scroll.scroll_y = top + PICK_CARD_H - vp.h;
    }
}

// The cards on screen, then Random and Start. A card scrolled out of view takes no pointer and no spatial focus;
// the grid's own walk (below) reaches it.
static void pick_focus_items(const SeasonPickState* state, int count, UiFocusItem items[MAX_LOADED_TEAMS + 2])
{
    for (int i = 0; i < count; i++) {
        const UiRect card = pick_club_card_rect(i, state->scroll.scroll_y);
        items[i] = (UiFocusItem){card, (i == state->focus) || pick_card_visible(card)};
    }
    items[count] = (UiFocusItem){pick_random_btn_rect(), 1};
    items[count + 1] = (UiFocusItem){pick_start_btn_rect(), 1};
}

// A grid that scrolls keeps the arrows while a card lies that way, row by row, so a card out of view is still
// reached; at the grid's edge, and from the two buttons, focus moves spatially.
static int pick_grid_step(SeasonPickState* state, int count, UiDir dir)
{
    const int cur = state->focus;
    if (cur >= count) return 0;
    const int col = cur % PICK_COLS;
    int next = -1;
    if (dir == UI_DIR_LEFT && col > 0) next = cur - 1;
    if (dir == UI_DIR_RIGHT && col + 1 < PICK_COLS && cur + 1 < count) next = cur + 1;
    if (dir == UI_DIR_UP && cur >= PICK_COLS) next = cur - PICK_COLS;
    if (dir == UI_DIR_DOWN && cur + PICK_COLS < count) next = cur + PICK_COLS;
    if (next < 0) return 0;
    state->focus = next;
    pick_ensure_visible(state, count);
    return 1;
}

static ScreenResult
pick_activate(SeasonPickState* state, const SeasonSetupState* setup, int item, int count, unsigned int* rng_seed)
{
    const int need = season_field_size(&setup->config, count);
    if (item == count) {
        draw_random_field(state, setup, count, rng_seed);
    } else if (item == count + 1) {
        if (count_picked_clubs(state, count) == need) return SCREEN_DONE;
    } else if (item >= 0 && item < count && item != setup->user_club) {
        if (state->picked[item]) {
            state->picked[item] = 0;
        } else if (count_picked_clubs(state, count) < need) {
            state->picked[item] = 1;
            // The field is full: Start is the natural next step.
            if (count_picked_clubs(state, count) == need) state->focus = count + 1;
        }
    }
    return SCREEN_STAY;
}

ScreenResult update_season_pick(
    SeasonPickState* state, const SeasonSetupState* setup, int catalog_count, const KeyStates* keyStates,
    const PointerState* pointer, unsigned int* rng_seed
)
{
    const int count = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    if (state->focus < 0 || state->focus > count + 1) state->focus = 0;
    ui_scroll_pane_update(&state->scroll, pick_grid_viewport(), pick_grid_content_height(count), 16.0f, pointer);

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    UiFocusItem items[MAX_LOADED_TEAMS + 2];
    pick_focus_items(state, count, items);
    const int chosen = ui_focus_chosen(items, count + 2, pointer, &nav, &state->focus);
    if (chosen >= 0) return pick_activate(state, setup, chosen, count, rng_seed);

    const UiDir dir = ui_nav_dir(&nav);
    if (!pick_grid_step(state, count, dir)) state->focus = ui_focus_neighbor(items, count + 2, state->focus, dir);
    return SCREEN_STAY;
}

void draw_season_pick(
    const SeasonPickState* state, const SeasonSetupState* setup, const TeamData* catalog, int catalog_count,
    const PointerState* pointer, const ScreenGeometry* screen, Language lang
)
{
    draw_text_2d(
        i18n_get(lang, STR_SEASON_PICK_CLUBS_TITLE), VIRTUAL_WIDTH * 0.5f, 26.0f, ui_text_unchecked(58.0f),
        TEXT_ALIGN_CENTER
    );

    int need = season_field_size(&setup->config, catalog_count);
    int picked = count_picked_clubs(state, catalog_count);
    char count_buf[64];
    snprintf(count_buf, sizeof(count_buf), i18n_get(lang, STR_SEASON_PICK_COUNT_FMT), picked, need);
    draw_text_2d(count_buf, VIRTUAL_WIDTH * 0.5f, 102.0f, ui_text_unchecked(28.0f), TEXT_ALIGN_CENTER);

    ui_draw_panel(pick_panel_rect());
    const int count = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    const UiRect vp = pick_grid_viewport();
    const float content_h = pick_grid_content_height(count);
    render_set_scissor_2d(screen, vp.x, vp.y, vp.w, vp.h);
    for (int i = 0; i < count; i++) {
        UiRect r = pick_club_card_rect(i, state->scroll.scroll_y);
        if (r.y + r.h < vp.y || r.y > vp.y + vp.h) continue;
        UiButtonResult st = ui_button_interact(r, pointer, i != setup->user_club);
        int is_picked = state->picked[i] ? 1 : 0;
        int is_user = (i == setup->user_club);
        int light = ui_draw_row_bg(r, state->focus == i, is_picked, st.hovered, st.pressed, 0);
        float tr = light ? 0.96f : 0.08f;
        float tg = light ? 0.99f : 0.12f;
        float tb = light ? 0.86f : 0.05f;

        ui_draw_kit_swatch((UiRect){r.x + 16.0f, r.y + 17.0f, 30.0f, 40.0f}, &catalog[i].kit);
        const char* name = catalog[i].name;
        unsigned int len = (unsigned int)strlen(name);
        float f = font_atlas_fit_size(get_font_atlas(), name, len, r.w - 150.0f, 30.0f, 18.0f);
        print_text_2d_rgba(name, len, r.x + 62.0f, r.y + (r.h - f) * 0.5f, ui_text_unchecked(f), tr, tg, tb, 1.0f);

        const char* tag = is_user ? "*" : (is_picked ? "OK" : "");
        if (tag[0] != '\0') {
            print_text_2d_rgba(
                tag, (unsigned int)strlen(tag), r.x + r.w - 58.0f, r.y + 22.0f, ui_text_unchecked(26.0f), tr, tg, tb,
                0.9f
            );
        }
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(vp, content_h, 16.0f, &state->scroll, pointer);

    ui_draw_button(
        pick_random_btn_rect(), i18n_get(lang, STR_SETUP_RANDOM), ui_text_unchecked(30.0f), UI_BTN_SUBTLE,
        state->focus == count, 1, pointer
    );
    ui_draw_button(
        pick_start_btn_rect(), i18n_get(lang, STR_SEASON_START), ui_text_unchecked(34.0f), UI_BTN_PRIMARY,
        state->focus == count + 1, picked == need, pointer
    );
}
