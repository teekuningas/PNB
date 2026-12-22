#include "season_pick_menu.h"

#include <stdio.h>
#include <string.h>
#include "font.h"
#include "ui_draw.h"
#include "rng.h"
#include "i18n.h"
#include "render.h"
#include "ui_layout.h"

#define PICK_MOST_WIDTH 1500.0f
#define PICK_PAD 20.0f
#define PICK_CARD_LEAST 230.0f
#define PICK_CARD_GAP 12.0f

SeasonPickLayout season_pick_layout(int count, const UiFrame* ui)
{
    const float control_h = ui_control_height(&ui->metrics);
    const UiScaffoldNeeds needs = {
        .most_w = PICK_MOST_WIDTH,
        .body_h = ui_grid_height(3, 1, control_h, PICK_CARD_GAP) + 2.0f * PICK_PAD,
        .dock_rows = 1,
        .beside_w = UI_LESSER_WIDTH,
    };
    SeasonPickLayout layout = {.at = ui_scaffold(ui, &needs)};
    layout.random = layout.at.beside;
    if (layout.random.w > UI_LESSER_WIDTH) layout.random.w = UI_LESSER_WIDTH;
    layout.cards = ui_grid_fitted(
        ui_inset(layout.at.body, PICK_PAD), count, PICK_CARD_LEAST, control_h, PICK_CARD_GAP, PICK_CARD_GAP, 0
    );
    layout.panel = layout.at.body;
    const float spare = layout.cards.viewport.h - ui_grid_content_height(&layout.cards);
    if (spare > 0.0f) {
        layout.panel = ui_rest(layout.at.body, layout.at.body.h - spare);
        layout.cards.viewport = ui_inset(layout.panel, PICK_PAD);
    }
    return layout;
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
    const PointerState* pointer, const UiFrame* ui, unsigned int* rng_seed
)
{
    const int count = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    if (state->focus < 0 || state->focus > count + 1) state->focus = 0;
    const SeasonPickLayout layout = season_pick_layout(count, ui);
    ui_scroll_pane_update(
        &state->scroll, layout.cards.viewport, ui_grid_content_height(&layout.cards), UI_SCROLLBAR_WIDTH, pointer
    );

    const UiNav nav = ui_nav_from_any(keyStates);
    if (nav.back) return SCREEN_BACK;

    const int need = season_field_size(&setup->config, count);
    // The cards, then Random and Start.
    UiFocusItem items[MAX_LOADED_TEAMS + 2];
    ui_grid_focus_items(&layout.cards, &state->scroll, state->focus, items);
    items[count] = (UiFocusItem){layout.random, 1};
    items[count + 1] = (UiFocusItem){layout.at.way_on, count_picked_clubs(state, count) == need};
    const int chosen = ui_focus_chosen(items, count + 2, pointer, &nav, &state->focus);
    if (chosen >= 0) return pick_activate(state, setup, chosen, count, rng_seed);
    ui_grid_move_focus(&layout.cards, &state->scroll, items, count + 2, &state->focus, ui_nav_dir(&nav));
    return SCREEN_STAY;
}

void draw_season_pick(
    const SeasonPickState* state, const SeasonSetupState* setup, const TeamData* catalog, int catalog_count,
    const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen, Language lang
)
{
    const UiMetrics* m = &ui->metrics;
    const int count = (catalog_count > MAX_LOADED_TEAMS) ? MAX_LOADED_TEAMS : catalog_count;
    const SeasonPickLayout layout = season_pick_layout(count, ui);
    const int need = season_field_size(&setup->config, catalog_count);
    const int picked = count_picked_clubs(state, catalog_count);
    char count_line[64];
    snprintf(count_line, sizeof(count_line), i18n_get(lang, STR_SEASON_PICK_COUNT_FMT), picked, need);
    ui_draw_heading(layout.at.heading, i18n_get(lang, STR_SEASON_PICK_CLUBS_TITLE), count_line, m);

    ui_draw_panel(layout.panel);
    const UiRect view = layout.cards.viewport;
    render_set_scissor_2d(screen, layout.panel.x, view.y - 6.0f, layout.panel.w, view.h + 12.0f);
    for (int i = 0; i < count; i++) {
        const UiRect card = ui_grid_item(&layout.cards, &state->scroll, i);
        const int is_user = (i == setup->user_club);
        const int pressable = !is_user && ui_grid_shows(&layout.cards, &state->scroll, i);
        const UiButtonResult st = ui_button_interact(card, pointer, pressable);
        const int light =
            ui_draw_row_bg(card, catalog[i].name, state->focus == i, state->picked[i], st.hovered, st.pressed, 0);

        const float swatch = 30.0f;
        const float cy = card.y + 0.5f * card.h;
        const UiCut kit = ui_cut_left(ui_inset(card, 14.0f), swatch, 12.0f);
        const UiCut tag = ui_cut_right(kit.rest, is_user ? 16.0f : 0.0f, is_user ? 8.0f : 0.0f);
        ui_draw_kit_swatch((UiRect){kit.strip.x, cy - 0.5f * swatch, swatch, swatch}, &catalog[i].kit);
        ui_draw_words_left(catalog[i].name, tag.rest.x, cy, tag.rest.w, ui_text(m, UI_TEXT_LABEL), light);
        // The amber says who is in; the star says which club is yours and stays.
        if (is_user) ui_draw_star_2d(tag.strip.x + 8.0f, cy, 11.0f);
    }
    render_clear_scissor_2d();
    ui_draw_scrollbar(view, ui_grid_content_height(&layout.cards), UI_SCROLLBAR_WIDTH, &state->scroll, pointer);

    const UiTextSize words = ui_text(m, UI_TEXT_BODY);
    ui_draw_button(
        layout.random, i18n_get(lang, STR_SETUP_RANDOM), words, UI_BTN_SUBTLE, state->focus == count, 1, pointer
    );
    ui_draw_button(
        layout.at.way_on, i18n_get(lang, STR_SEASON_START), words, UI_BTN_PRIMARY, state->focus == count + 1,
        picked == need, pointer
    );
}
