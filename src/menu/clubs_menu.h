#ifndef CLUBS_MENU_H
#define CLUBS_MENU_H

#include "i18n.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "render.h"
#include "resource_manager.h"
#include "team_data.h"
#include "ui_scaffold.h"

#define CLUBS_PALETTE_COUNT 18

typedef struct {
    UiScaffold at;
    UiRect left_panel;
    UiScrollListSpec club_list;
    UiTabStripSpec tabs;
    UiRect workspace_panel;
    UiRect workspace_viewport;
    UiRect btn_export;
    UiRect btn_import;
    UiRect btn_reset;
    UiRect btn_retry;
    // Kit tab (scrolled rects inside workspace_viewport)
    UiRect kit_name_label;
    UiRect kit_name;
    UiRect kit_copy;
    UiRect kit_delete;
    UiRect kit_preview_panel;
    UiRect kit_choice[2];
    UiRect kit_clash;
    UiRect kit_pattern_label;
    UiRect kit_pattern[4];
    UiRect kit_pants_stripe;
    UiRect kit_random_colors;
    UiRect kit_part[6];
    UiRect kit_swatch[CLUBS_PALETTE_COUNT];
    // Roster tab (scrolled rects inside workspace_viewport)
    UiRect roster_header;
    UiRect roster_row[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_name[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_spd_dec[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_spd_val[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_spd_inc[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_pwr_dec[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_pwr_val[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_pwr_inc[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_up[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_down[PLAYERS_IN_TEAM + JOKER_COUNT];
    UiRect roster_note;
    float work_content_h;
    int wide;
    int editing; // 1 when workspace is shown (always 1 in wide, narrow_editing in narrow)
    int work_wide; // 1 when workspace fits 2-column kit / 1-line roster rows
    int work_scrollbar;
} ClubsLayout;

typedef struct {
    UiRect modal;
    UiRect title;
    UiRect folder;
    UiScrollListSpec list;
    UiRect btn_import;
    UiRect btn_refresh;
    UiRect btn_close;
} ClubsImportLayout;

ClubsLayout clubs_layout(const ClubsMenuState* state, int num_teams, int num_players, const UiFrame* ui, Language lang);
ClubsImportLayout clubs_import_layout(int count, const UiFrame* ui);

void init_clubs_menu(ClubsMenuState* state, int num_teams);
int clubs_menu_is_capturing(const ClubsMenuState* state);
// A card stands over the screen, the name's keyboard or the import picker, with its own way to close.
int clubs_menu_has_card(const ClubsMenuState* state);
// Handles the top-left Back button click (steps out of narrow editor/modal before leaving the screen).
ScreenResult clubs_menu_back_clicked(ClubsMenuState* state, const UiFrame* ui);

// The club list chooses the club its workspace edits.
ScreenResult update_clubs_menu(
    ClubsMenuState* state, TeamCatalog* catalog, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang, const RawInputState* raw
);

void draw_clubs_menu(
    const ClubsMenuState* state, const TeamData* teams, int num_teams, const PointerState* pointer, const UiFrame* ui,
    const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* CLUBS_MENU_H */
