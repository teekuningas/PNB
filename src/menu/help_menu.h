#ifndef HELP_MENU_H
#define HELP_MENU_H

#include "i18n.h"
#include "menu_types.h"
#include "render.h"
#include "key_states.h"
#include "pointer_state.h"
#include "resource_manager.h"
#include "ui_scaffold.h"

#define HELP_PAGE_COUNT 6

void init_help_menu(HelpMenuState* state);
// The page is one column no wider than a line reads well, under its tabs, with Previous at the left and Next at the
// right.
typedef struct {
    UiScaffold at;
    UiTabStripSpec tabs;
    UiRect page; // the text's own room in the panel
    float content_h;
    UiTextSize text;
    float line_h;
    UiRect prev;
} HelpLayout;
HelpLayout help_layout(int page, const UiFrame* ui, Language lang);

// Reading: Next (where focus opens) reads on, the tabs and the strafe pair turn pages, and the page scrolls.
ScreenResult update_help_menu(
    HelpMenuState* state, const KeyStates* keyStates, const PointerState* pointer, const UiFrame* ui, Language lang
);
void draw_help_menu(
    const HelpMenuState* state, const PointerState* pointer, const UiFrame* ui, const ScreenGeometry* screen,
    Language lang, ResourceManager* rm
);

#endif /* HELP_MENU_H */
