#ifndef MENU_HELPERS_H
#define MENU_HELPERS_H

#include "menu_types.h"
#include "session.h"
#include "game_setup.h"
#include "resource_manager.h"
#include "rules_pure/match_phase.h"

void launch_game_from_menu(StateInfo* stateInfo, const GameSetup* gameSetup, unsigned int* rng_seed);
void reset_menu_for_new_game(MenuData* menuData, StateInfo* stateInfo);

// Draws the full-screen 2D background quad for menus (caller must call begin_2d_render first).
void draw_menu_layout_2d(ResourceManager* rm);

// Draws the standard menu selection arrow at (x, y) in virtual 1920x1080 coordinates.
void draw_menu_arrow_2d(ResourceManager* rm, float x, float y, float size);

// --- 2D Text Rendering Framework ---

typedef enum { TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER } TextAlign;

void draw_text_2d(const char* text, float x, float y, float size, TextAlign align);
void draw_text_2d_alpha(const char* text, float x, float y, float size, TextAlign align, float alpha);
void draw_text_2d_fit(const char* text, float x, float y, float max_width, float size, TextAlign align);
void draw_text_2d_fit_alpha(
    const char* text, float x, float y, float max_width, float size, TextAlign align, float alpha
);
void draw_text_block_2d(const char* text, float x, float y, float width, float size, float line_spacing);

// Computes an X coordinate for a right-side selection arrow positioned `gap` pixels past
// the right edge of a centered label.
float menu_arrow_x_for_centered(float center_x, const char* text, float text_size, float gap);

// Draws one centered "phase   a - b" line per match phase, from the first period up to and including
// `last`. `phase_runs` is indexed by MatchPhaseKind (the contest row is the total over its rounds).
void draw_phase_score_lines(const int phase_runs[4][2], MatchPhaseKind last, float first_y, float spacing);

// Draws standard localized footer key hints formatted dynamically from active keybindings.
void draw_menu_key_hint_2d(float y);
void draw_continue_key_hint_2d(float y);

#endif /* MENU_HELPERS_H */
