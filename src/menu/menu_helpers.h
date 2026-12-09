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

// --- 2D Text Rendering Framework ---

typedef enum { TEXT_ALIGN_LEFT, TEXT_ALIGN_CENTER } TextAlign;

void draw_text_2d(const char* text, float x, float y, float size, TextAlign align);
void draw_text_2d_fit(const char* text, float x, float y, float max_width, float size, TextAlign align);
void draw_text_2d_fit_alpha(
    const char* text, float x, float y, float max_width, float size, TextAlign align, float alpha
);
void draw_text_block_2d(const char* text, float x, float y, float width, float size, float line_spacing);

// Draws one centered "phase   a - b" line per match phase, from `first` up to and including `last`.
// `phase_runs` is indexed by MatchPhaseKind (the contest row is the total over its rounds).
void draw_phase_score_lines(
    const int phase_runs[4][2], MatchPhaseKind first, MatchPhaseKind last, float first_y, float spacing
);

// Draws standard localized footer key hints formatted dynamically from active keybindings.
void draw_menu_key_hint_2d(float y);
void draw_continue_key_hint_2d(float y);

#endif /* MENU_HELPERS_H */
