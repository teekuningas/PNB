#include "menu_helpers.h"
#include <stdio.h>
#include <string.h>
#include "display.h"
#include "session.h"
#include "resource_manager.h"
#include "render.h"
#include "font.h"
#include "i18n.h"
#include "input_profile.h"
#include "key_config.h"
#include "text_layout.h"
#include "front_menu.h"
#include "cup_menu.h"
#include "game_setup.h"
#include "cup.h"
#include "match_labels.h"

#define TEXT_WRAP_MAX_LINES 64
#define TEXT_FIT_MIN_SIZE 16.0f

void draw_menu_layout_2d(ResourceManager* rm)
{
    RenderTexture tex = resource_manager_get_texture(rm, "data/textures/empty_background.png");
    // Extend vertically past [0, VIRTUAL_HEIGHT] so narrower viewports down to MIN_ASPECT_RATIO
    // fill seamlessly with the native meadow-lime backdrop instead of black letterbox bars.
    draw_texture_2d(tex, 0.0f, -400.0f, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT + 800.0f);
}

void draw_menu_arrow_2d(ResourceManager* rm, float x, float y, float size)
{
    draw_texture_2d(resource_manager_get_texture(rm, "data/textures/arrow.png"), x, y, size, size);
}

// Apply the batting orders chosen in the menu without touching the scoreboard's
// period/inning/run counters — used by the RETURN paths that resume an
// in-progress game rather than starting a fresh one.
static void apply_batting_orders(StateInfo* stateInfo, const GameSetup* gameSetup)
{
    memcpy(
        stateInfo->rules->scoreboard.teams[0].batter_order, gameSetup->team1_batting_order,
        sizeof(gameSetup->team1_batting_order)
    );
    memcpy(
        stateInfo->rules->scoreboard.teams[1].batter_order, gameSetup->team2_batting_order,
        sizeof(gameSetup->team2_batting_order)
    );
    stateInfo->rules->scoreboard.teams[0].batter_order_index = 0;
    stateInfo->rules->scoreboard.teams[1].batter_order_index = 0;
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
        int pairCount = gameSetup->homerun_choice_count;
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < pairCount; j++) {
                stateInfo->rules->scoreboard.teams[0].batter_runner_indices[i][j] = gameSetup->homerun_choices1[i][j];
                stateInfo->rules->scoreboard.teams[1].batter_runner_indices[i][j] = gameSetup->homerun_choices2[i][j];
            }
        }
        stateInfo->rules->scoreboard.pair_count = pairCount;
        stateInfo->rules->homerun_contest.pair_index = 0;
        return_to_game(stateInfo);
    } break;
    }
}

void reset_menu_for_new_game(MenuData* menuData, StateInfo* stateInfo)
{
    // Reset the pending game setup to a clean state
    memset(&menuData->pending_game_setup, 0, sizeof(GameSetup));
    for (int i = 0; i < PLAYERS_IN_TEAM + JOKER_COUNT; i++) {
        menuData->pending_game_setup.team1_batting_order[i] = i;
        menuData->pending_game_setup.team2_batting_order[i] = i;
    }

    if (stateInfo->rules->scoreboard.is_cup_game != 1 || stateInfo->cup == NULL) {
        init_front_menu_state(&menuData->front_menu);
        menuData->stage = MENU_STAGE_FRONT;
    } else {
        init_cup_menu(&menuData->cup_menu, stateInfo);
        menuData->stage = MENU_STAGE_CUP;
        open_cup_ongoing_menu(&menuData->cup_menu, stateInfo->cup);
    }
}

void draw_text_2d_alpha(const char* text, float x, float y, float size, TextAlign align, float alpha)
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

void draw_text_2d(const char* text, float x, float y, float size, TextAlign align)
{
    draw_text_2d_alpha(text, x, y, size, align, 1.0f);
}

void draw_text_2d_fit_alpha(
    const char* text, float x, float y, float max_width, float size, TextAlign align, float alpha
)
{
    if (!text) return;

    unsigned int len = (unsigned int)strlen(text);
    float fitted = font_atlas_fit_size(get_font_atlas(), text, len, max_width, size, TEXT_FIT_MIN_SIZE);
    float final_y = y + (size - fitted) * 0.5f;
    draw_text_2d_alpha(text, x, final_y, fitted, align, alpha);
}

void draw_text_2d_fit(const char* text, float x, float y, float max_width, float size, TextAlign align)
{
    draw_text_2d_fit_alpha(text, x, y, max_width, size, align, 1.0f);
}

void draw_text_block_2d(const char* text, float x, float y, float width, float size, float line_spacing)
{
    if (!text) return;

    TextLine lines[TEXT_WRAP_MAX_LINES];
    int count = text_layout_wrap(get_font_atlas(), text, width, size, lines, TEXT_WRAP_MAX_LINES);
    for (int i = 0; i < count; i++) {
        if (lines[i].length > 0) {
            print_text_2d(text + lines[i].start, lines[i].length, x, y + (float)i * line_spacing, size);
        }
    }
}

float menu_arrow_x_for_centered(float center_x, const char* text, float text_size, float gap)
{
    if (!text) return center_x + gap;
    float w = get_text_width_2d(text, (unsigned int)strlen(text), text_size);
    return center_x + w * 0.5f + gap;
}

void draw_menu_key_hint_2d(float y)
{
    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();
    char dir_buf[64];
    char hint[192];

    input_profile_format_directions(profile, bindings, 0, lang, 1, dir_buf, sizeof(dir_buf));
    snprintf(
        hint, sizeof(hint), i18n_get(STR_MENU_KEY_HINT_FMT), dir_buf,
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_ACTION, lang),
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_SECOND_ACTION, lang)
    );
    draw_text_2d_fit(hint, VIRTUAL_WIDTH * 0.5f, y, VIRTUAL_WIDTH - 160.0f, 28.0f, TEXT_ALIGN_CENTER);
}

void draw_continue_key_hint_2d(float y)
{
    const KeyBindings* bindings = key_config_get_active();
    const InputProfile* profile = input_profile_get_active();
    const Language lang = i18n_get_language();
    char hint[128];

    snprintf(
        hint, sizeof(hint), i18n_get(STR_GAME_OVER_CONTINUE_HINT_FMT),
        input_profile_control_label(profile, bindings, 0, INPUT_CONTROL_ACTION, lang)
    );
    draw_text_2d_fit(hint, VIRTUAL_WIDTH * 0.5f, y, VIRTUAL_WIDTH - 120.0f, 30.0f, TEXT_ALIGN_CENTER);
}

void draw_phase_score_lines(const int phase_runs[4][2], MatchPhaseKind last, float first_y, float spacing)
{
    const Language lang = i18n_get_language();
    char line[128];
    for (int kind = MATCH_PHASE_FIRST_PERIOD; kind <= (int)last && kind <= MATCH_PHASE_HOMERUN_CONTEST; kind++) {
        snprintf(
            line, sizeof(line), i18n_get(STR_PHASE_SCORE_FMT), match_phase_name((MatchPhaseKind)kind, lang),
            phase_runs[kind][0], phase_runs[kind][1]
        );
        draw_text_2d(line, VIRTUAL_WIDTH / 2.0f, first_y + (float)kind * spacing, 40.0f, TEXT_ALIGN_CENTER);
    }
}
