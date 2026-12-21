#ifndef FRONT_MENU_H
#define FRONT_MENU_H

#include "i18n.h"
#include "menu_types.h"
#include "key_states.h"
#include "pointer_state.h"
#include "resource_manager.h"
#include "render.h"
#include "ui_layout.h"

// The four modes, then the 2x2 grid of utilities.
typedef enum {
    FRONT_ITEM_PLAY = 0,
    FRONT_ITEM_SEASON = 1,
    FRONT_ITEM_CONTEST = 2,
    FRONT_ITEM_CLUBS = 3,
    FRONT_ITEM_CONTROLS = 4,
    FRONT_ITEM_HELP = 5,
    FRONT_ITEM_LANGUAGE = 6,
    FRONT_ITEM_QUIT = 7,
    FRONT_ITEM_COUNT = 8
} FrontItem;

void init_front_menu_state(FrontMenuState* state);
// SCREEN_DONE when an item is chosen that opens something; front_menu_chosen says which. `ui` places the items, as
// draw_front_menu does with the same frame.
ScreenResult update_front_menu(
    FrontMenuState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui, Language* lang
);
FrontItem front_menu_chosen(const FrontMenuState* state);
// Where an item is on this frame: the place update_front_menu presses and draw_front_menu draws.
UiRect front_menu_item_rect(const UiFrame* ui, Language lang, FrontItem item);

// Orthographic front menu rendering (background, figures, interactive buttons, text)
void draw_front_menu(
    const FrontMenuState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
);

#endif /* FRONT_MENU_H */
