#include "season_menu.h"

#include <string.h>
#include "menu_helpers.h"
#include "season_champions_menu.h"
#include "season_entry_menu.h"
#include "season_hub_menu.h"
#include "season_pick_menu.h"
#include "season_ceremony_menu.h"
#include "season_setup_menu.h"
#include "season_slots_menu.h"

void init_season_menu(SeasonMenuState* state, const Season* season)
{
    memset(state, 0, sizeof(*state));
    state->screen = SEASON_SCREEN_ENTRY;
    enter_season_entry(&state->entry, season);
}

void open_season_hub(SeasonMenuState* state, const Season* season)
{
    if (!season) return;
    state->screen = SEASON_SCREEN_HUB;
    enter_season_hub(&state->hub, season);
}

void open_season_ceremony(SeasonMenuState* state, const Season* season)
{
    season_champions_enshrine(season);
    state->screen = SEASON_SCREEN_CEREMONY;
    enter_season_ceremony(&state->ceremony);
}

static void open_season_slots(SeasonMenuState* state)
{
    state->screen = SEASON_SCREEN_LOAD;
    enter_season_slots(&state->slots);
}

// Back from each page returns to the page it was opened from, as that page was left; from the front door it
// leaves the Season.
ScreenResult season_menu_back(SeasonMenuState* state)
{
    switch (state->screen) {
    case SEASON_SCREEN_ENTRY:
        return SCREEN_BACK;
    case SEASON_SCREEN_SETUP:
        if (state->setup.picking_club) {
            state->setup.picking_club = 0;
            break;
        }
        state->screen = SEASON_SCREEN_ENTRY;
        break;
    case SEASON_SCREEN_HUB:
    case SEASON_SCREEN_LOAD:
    case SEASON_SCREEN_CHAMPIONS:
        state->screen = SEASON_SCREEN_ENTRY;
        break;
    case SEASON_SCREEN_PICK_CLUBS:
        state->screen = SEASON_SCREEN_SETUP;
        break;
    case SEASON_SCREEN_CEREMONY:
        state->screen = SEASON_SCREEN_HUB;
        break;
    }
    return SCREEN_STAY;
}

// The Hub's main action: the champions' ceremony once the season is over, the user's match when they play today, else
// the day is simulated and the Hub shows what it brought.
static ScreenResult
play_season_day(SeasonMenuState* state, Season* season, SeasonMatchLaunch* out_launch, unsigned int* rng_seed)
{
    if (season_is_finished(season)) {
        open_season_ceremony(state, season);
        return SCREEN_STAY;
    }
    SeasonScheduledSlot user_slot;
    if (season_find_user_match_today(season, &user_slot)) {
        const int user_is_a = (user_slot.club_a == season->user_club);
        out_launch->clubs[0] = user_slot.club_a;
        out_launch->clubs[1] = user_slot.club_b;
        out_launch->control[0] = user_is_a ? CONTROL_PLAYER_1 : CONTROL_AI;
        out_launch->control[1] = user_is_a ? CONTROL_AI : CONTROL_PLAYER_1;
        out_launch->innings = season->config.innings_per_period;
        out_launch->slot = user_slot;
        return SCREEN_DONE;
    }
    season_finish_day(season, NULL, rng_seed);
    season_autosave(season);
    if (season_is_finished(season)) {
        open_season_ceremony(state, season);
    } else {
        season_hub_show_day(&state->hub, season);
    }
    return SCREEN_STAY;
}

static void retry_season_autosave(SeasonHubState* hub, Season* season)
{
    hub->copy_status = WRITE_FAILED;
    hub->copy_path[0] = '\0';
    hub->copy_flash = 90;
    if (!season) return;
    hub->copy_status = season_autosave(season);
    season_record_path(hub->copy_path, sizeof(hub->copy_path), season->id);
}

static void keep_season_copy(SeasonHubState* hub, const Season* season)
{
    hub->copy_status = WRITE_FAILED;
    hub->copy_path[0] = '\0';
    hub->copy_flash = 90;
    Season* copy = season_clone_copy(season);
    if (!copy) return;
    hub->copy_status = season_autosave(copy);
    season_record_path(hub->copy_path, sizeof(hub->copy_path), copy->id);
    season_destroy(copy);
}

// What each page's work opens: the page's choice decides the next page.
static ScreenResult season_page_done(
    SeasonMenuState* state, Season** season_ref, const TeamCatalog* catalog, SeasonMatchLaunch* out_launch,
    unsigned int* rng_seed
)
{
    switch (state->screen) {
    case SEASON_SCREEN_ENTRY:
        if (state->entry.focus == SEASON_ENTRY_CONTINUE) {
            open_season_hub(state, *season_ref);
        } else if (state->entry.focus == SEASON_ENTRY_NEW) {
            state->screen = SEASON_SCREEN_SETUP;
            enter_season_setup(&state->setup, catalog->count);
        } else if (state->entry.focus == SEASON_ENTRY_LOAD) {
            open_season_slots(state);
        } else {
            state->screen = SEASON_SCREEN_CHAMPIONS;
            enter_season_champions(&state->champions);
        }
        break;
    case SEASON_SCREEN_SETUP:
        if (season_setup_needs_pick(&state->setup, catalog->count)) {
            state->screen = SEASON_SCREEN_PICK_CLUBS;
            enter_season_pick(&state->pick, &state->setup, catalog->count, rng_seed);
        } else if (launch_new_season(&state->setup, NULL, season_ref, catalog, rng_seed)) {
            open_season_hub(state, *season_ref);
        }
        break;
    case SEASON_SCREEN_PICK_CLUBS:
        if (launch_new_season(&state->setup, state->pick.picked, season_ref, catalog, rng_seed)) {
            open_season_hub(state, *season_ref);
        }
        break;
    case SEASON_SCREEN_HUB:
        if (season_hub_chosen(&state->hub) == SEASON_HUB_SAVE) {
            if (season_save_status(*season_ref) == WRITE_FAILED) {
                retry_season_autosave(&state->hub, *season_ref);
            } else {
                keep_season_copy(&state->hub, *season_ref);
            }
            break;
        }
        return play_season_day(state, *season_ref, out_launch, rng_seed);
    case SEASON_SCREEN_CEREMONY:
        state->screen = SEASON_SCREEN_HUB;
        break;
    case SEASON_SCREEN_LOAD:
        open_season_hub(state, *season_ref);
        break;
    case SEASON_SCREEN_CHAMPIONS:
        break;
    }
    return SCREEN_STAY;
}

static ScreenResult update_season_page(
    SeasonMenuState* state, Season** season_ref, const TeamCatalog* catalog, const KeyStates* keyStates,
    const PointerState* pointer, const UiFrame* ui, Language lang, unsigned int* rng_seed
)
{
    switch (state->screen) {
    case SEASON_SCREEN_ENTRY:
        return update_season_entry(&state->entry, *season_ref, keyStates, pointer, ui);
    case SEASON_SCREEN_SETUP:
        return update_season_setup(&state->setup, catalog->count, keyStates, pointer, ui, lang);
    case SEASON_SCREEN_PICK_CLUBS:
        return update_season_pick(&state->pick, &state->setup, catalog->count, keyStates, pointer, ui, rng_seed);
    case SEASON_SCREEN_HUB:
        return update_season_hub(&state->hub, *season_ref, keyStates, pointer, ui, lang);
    case SEASON_SCREEN_CEREMONY:
        return update_season_ceremony(&state->ceremony, *season_ref, keyStates, pointer, ui);
    case SEASON_SCREEN_LOAD:
        return update_season_slots(&state->slots, season_ref, keyStates, pointer, ui, lang);
    case SEASON_SCREEN_CHAMPIONS:
        return update_season_champions(&state->champions, keyStates, pointer, ui);
    }
    return SCREEN_STAY;
}

ScreenResult update_season_menu(
    SeasonMenuState* state, Season** season_ref, const TeamCatalog* catalog, const KeyStates* keyStates,
    const PointerState* pointer, const UiFrame* ui, Language lang, SeasonMatchLaunch* out_launch, unsigned int* rng_seed
)
{
    // A page that needs the season under way has nothing to show without one.
    const int needs_season = (state->screen == SEASON_SCREEN_HUB || state->screen == SEASON_SCREEN_CEREMONY);
    if (needs_season && *season_ref == NULL) state->screen = SEASON_SCREEN_ENTRY;

    const ScreenResult result = update_season_page(state, season_ref, catalog, keyStates, pointer, ui, lang, rng_seed);
    if (result == SCREEN_BACK) return season_menu_back(state);
    if (result == SCREEN_DONE) return season_page_done(state, season_ref, catalog, out_launch, rng_seed);
    return SCREEN_STAY;
}

void draw_season_menu(
    const SeasonMenuState* state, const Season* season, const TeamData* catalog, int catalog_count, Stadium* stadium,
    double alpha, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen, Language lang,
    ResourceManager* rm
)
{
    // The champions' ceremony stands out on the field; every other page of the season sits on the menu ground.
    if (state->screen == SEASON_SCREEN_CEREMONY && season != NULL) {
        draw_season_ceremony(&state->ceremony, season, stadium, alpha, pointer, ui, screen, lang, rm);
        return;
    }

    begin_2d_render(screen);
    draw_menu_layout_2d(rm, screen);

    switch (state->screen) {
    case SEASON_SCREEN_ENTRY:
        draw_season_entry(&state->entry, season, pointer, ui, lang);
        break;
    case SEASON_SCREEN_SETUP:
        draw_season_setup(&state->setup, catalog, catalog_count, pointer, ui, screen, lang);
        break;
    case SEASON_SCREEN_PICK_CLUBS:
        draw_season_pick(&state->pick, &state->setup, catalog, catalog_count, pointer, ui, screen, lang);
        break;
    case SEASON_SCREEN_HUB:
        if (season) draw_season_hub(&state->hub, season, pointer, ui, screen, lang);
        break;
    case SEASON_SCREEN_CEREMONY:
        break;
    case SEASON_SCREEN_LOAD:
        draw_season_slots(&state->slots, pointer, ui, screen, lang);
        break;
    case SEASON_SCREEN_CHAMPIONS:
        draw_season_champions(&state->champions, pointer, ui, screen, lang);
        break;
    }
}
