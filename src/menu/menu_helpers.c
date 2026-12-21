#include "menu_helpers.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "session.h"
#include "resource_manager.h"
#include "render.h"
#include "font.h"
#include "i18n.h"
#include "text_layout.h"
#include "front_menu.h"
#include "season_menu.h"
#include "game_setup.h"
#include "season.h"
#include "match_labels.h"

#define TEXT_WRAP_MAX_LINES 64
#define TEXT_FIT_MIN_SIZE 16.0f

const char* season_regular_format_label(SeasonRegularFormat format)
{
    switch (format) {
    case SEASON_REGULAR_ONCE:
        return i18n_get(STR_SEASON_ROUNDS_ONCE);
    case SEASON_REGULAR_TWICE:
        return i18n_get(STR_SEASON_ROUNDS_TWICE);
    case SEASON_REGULAR_SHORTENED:
        return i18n_get(STR_SEASON_ROUNDS_SHORTENED);
    case SEASON_REGULAR_NONE:
    default:
        return i18n_get(STR_SEASON_FMT_PLAYOFFS);
    }
}

void draw_menu_layout_2d(ResourceManager* rm)
{
    RenderTexture tex = resource_manager_get_texture(rm, "data/textures/empty_background.png");
    // Extend vertically past [0, VIRTUAL_HEIGHT] so narrower viewports down to MIN_ASPECT_RATIO
    // fill seamlessly with the native meadow-lime backdrop instead of black letterbox bars.
    draw_texture_2d(tex, 0.0f, -400.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT + 800.0f);
}

// Apply the batting orders chosen in the menu without touching the scoreboard's
// period/inning/run counters — used by the RETURN paths that resume an
// in-progress game rather than starting a fresh one.
static void apply_batting_orders(StateInfo* stateInfo, const GameSetup* gameSetup)
{
    for (int t = 0; t < 2; t++) {
        memcpy(
            stateInfo->rules->scoreboard.teams[t].batter_order, gameSetup->teams[t].batting_order,
            sizeof(gameSetup->teams[t].batting_order)
        );
        stateInfo->rules->scoreboard.teams[t].batter_order_index = 0;
    }
}

void launch_game_from_menu(StateInfo* stateInfo, const GameSetup* gameSetup, unsigned int* rng_seed)
{
    switch (gameSetup->launch_type) {
    case GAME_LAUNCH_NEW:
        initialize_game_from_menu(stateInfo, gameSetup, rng_seed);
        break;
    case GAME_LAUNCH_RETURN_INTER_PERIOD:
        apply_batting_orders(stateInfo, gameSetup);
        return_to_game(stateInfo);
        break;
    case GAME_LAUNCH_RETURN_SUPER_INNING:
        // Resume the game in the super inning the referee already set up (period
        // and run totals preserved). Only the new batting orders and the leading-off
        // team (chosen by the opening hutunkeitto's winner, §11) are applied.
        apply_batting_orders(stateInfo, gameSetup);
        stateInfo->rules->scoreboard.plays_first = gameSetup->plays_first;
        return_to_game(stateInfo);
        break;
    case GAME_LAUNCH_RETURN_HOMERUN_CONTEST: {
        int pairCount = gameSetup->contest_pairs;
        for (int t = 0; t < 2; t++) {
            for (int i = 0; i < 2; i++) {
                for (int j = 0; j < pairCount; j++) {
                    stateInfo->rules->scoreboard.teams[t].batter_runner_indices[i][j] =
                        gameSetup->teams[t].contest_line_up[i][j];
                }
            }
        }
        stateInfo->rules->scoreboard.pair_count = pairCount;
        stateInfo->rules->homerun_contest.pair_index = 0;
        return_to_game(stateInfo);
    } break;
    }
}

void match_rosters_from_catalog(StateInfo* stateInfo)
{
    if (stateInfo == NULL) return;
    stateInfo->match_rosters = stateInfo->catalog.teams;
    stateInfo->match_roster_count = stateInfo->catalog.count;
}

static void match_rosters_from_season(StateInfo* stateInfo)
{
    if (stateInfo == NULL || stateInfo->season == NULL) return;
    stateInfo->match_rosters = stateInfo->season->clubs;
    stateInfo->match_roster_count = stateInfo->season->num_clubs;
}

void begin_season_fixture(StateInfo* stateInfo, const SeasonScheduledSlot* slot)
{
    if (stateInfo == NULL || slot == NULL) return;
    match_rosters_from_season(stateInfo);
    stateInfo->season_fixture = (SeasonFixture){
        .active = 1,
        .is_playoff = slot->is_playoff,
        .match_index = slot->index,
        .club_a = slot->club_a,
        .club_b = slot->club_b,
        .crowns_champions = {
            season_match_crowns_champions(stateInfo->season, slot, 0),
            season_match_crowns_champions(stateInfo->season, slot, 1)
        },
    };
}

SeasonScheduledSlot season_fixture_slot(const SeasonFixture* fixture)
{
    SeasonScheduledSlot slot;
    memset(&slot, 0, sizeof(slot));
    slot.is_playoff = fixture->is_playoff;
    slot.index = fixture->match_index;
    slot.club_a = fixture->club_a;
    slot.club_b = fixture->club_b;
    return slot;
}

void reset_menu_for_new_game(MenuData* menuData, StateInfo* stateInfo)
{
    memset(&menuData->setup, 0, sizeof(menuData->setup));

    // The match is over; a season fixture returns to its Season, anything else to the front menu.
    const int was_fixture = stateInfo->season_fixture.active;
    stateInfo->season_fixture = (SeasonFixture){0};
    if (!was_fixture || stateInfo->season == NULL) {
        init_front_menu_state(&menuData->front_menu);
        menuData->stage = MENU_STAGE_FRONT;
    } else {
        init_season_menu(&menuData->season_menu, stateInfo->season);
        open_season_hub(&menuData->season_menu, stateInfo->season);
        menuData->stage = MENU_STAGE_SEASON;
    }
}

static void draw_text_2d_alpha(const char* text, float x, float y, UiTextSize size, TextAlign align, float alpha)
{
    if (!text) return;

    float final_x = x;
    unsigned int len = (unsigned int)strlen(text);

    if (align == TEXT_ALIGN_CENTER) {
        float text_width = get_text_width_2d(text, len, size);
        final_x = x - (text_width * 0.5f);
    }

    print_text_2d_rgba(text, len, final_x, y, size, 0.0f, 0.0f, 0.0f, alpha);
}

void draw_text_2d(const char* text, float x, float y, UiTextSize size, TextAlign align)
{
    draw_text_2d_alpha(text, x, y, size, align, 1.0f);
}

// Text too wide for `max_width` shrinks to fit, down to its floor, or TEXT_FIT_MIN_SIZE for text with no role yet.
static void draw_text_2d_fit_alpha(
    const char* text, float x, float y, float max_width, UiTextSize size, TextAlign align, float alpha
)
{
    if (!text) return;

    unsigned int len = (unsigned int)strlen(text);
    float fitted =
        font_atlas_fit_size(get_font_atlas(), text, len, max_width, size.units, ui_text_least(size, TEXT_FIT_MIN_SIZE));
    float final_y = y + (size.units - fitted) * 0.5f;
    draw_text_2d_alpha(text, x, final_y, ui_text_fitted(size, fitted), align, alpha);
}

void draw_text_2d_fit(const char* text, float x, float y, float max_width, UiTextSize size, TextAlign align)
{
    draw_text_2d_fit_alpha(text, x, y, max_width, size, align, 1.0f);
}

void draw_text_block_2d(const char* text, float x, float y, float width, UiTextSize size, float line_spacing)
{
    if (!text) return;

    TextLine lines[TEXT_WRAP_MAX_LINES];
    int count = text_layout_wrap(get_font_atlas(), text, width, size.units, lines, TEXT_WRAP_MAX_LINES);
    for (int i = 0; i < count; i++) {
        if (lines[i].length > 0) {
            print_text_2d(text + lines[i].start, lines[i].length, x, y + (float)i * line_spacing, size);
        }
    }
}

void draw_phase_score_lines(
    const int phase_runs[4][2], MatchPhaseKind first, MatchPhaseKind last, float first_y, float spacing
)
{
    const Language lang = i18n_get_language();
    char line[128];
    int row = 0;
    for (int kind = (int)first; kind <= (int)last && kind <= MATCH_PHASE_HOMERUN_CONTEST; kind++) {
        snprintf(
            line, sizeof(line), i18n_get(STR_PHASE_SCORE_FMT), match_phase_name((MatchPhaseKind)kind, lang),
            phase_runs[kind][0], phase_runs[kind][1]
        );
        draw_text_2d(
            line, VIRTUAL_WIDTH / 2.0f, first_y + (float)row * spacing, ui_text_unchecked(40.0f), TEXT_ALIGN_CENTER
        );
        row++;
    }
}

void draw_phase_score_row(
    const int phase_runs[4][2], MatchPhaseKind first, MatchPhaseKind last, float y, UiTextSize size
)
{
    const Language lang = i18n_get_language();
    char row[512] = "";
    for (int kind = (int)first; kind <= (int)last && kind <= MATCH_PHASE_HOMERUN_CONTEST; kind++) {
        char phase[128];
        snprintf(
            phase, sizeof(phase), i18n_get(STR_PHASE_SCORE_FMT), match_phase_name((MatchPhaseKind)kind, lang),
            phase_runs[kind][0], phase_runs[kind][1]
        );
        const size_t used = strlen(row);
        snprintf(row + used, sizeof(row) - used, "%s%s", (used > 0) ? "        " : "", phase);
    }
    draw_text_2d_fit(row, VIRTUAL_WIDTH / 2.0f, y, VIRTUAL_WIDTH - 360.0f, size, TEXT_ALIGN_CENTER);
}
