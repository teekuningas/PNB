#ifndef CONTROLS_MENU_H
#define CONTROLS_MENU_H

#include "i18n.h"
#include "input_router.h"
#include "key_config.h"
#include "key_states.h"
#include "menu_types.h"
#include "pointer_state.h"
#include "raw_input.h"
#include "render.h"
#include "resource_manager.h"
#include "ui_scaffold.h"

typedef struct {
    UiScaffold at;
    UiTabStripSpec tabs;
    UiRect panel;
    UiRect viewport;
    UiRect kb_head[2];
    UiRect row[KEY_BIND_SLOT_COUNT];
    UiRect reset;
    UiRect reset_hint;
    UiRect diag_export;
    float content_h;
    float row_h;
    int wide;
    int has_scrollbar;
} ControlsLayout;

ControlsLayout controls_layout(const ControlsMenuState* state, const UiFrame* ui, Language lang);

void init_controls_menu(ControlsMenuState* state);
int controls_menu_is_capturing(const ControlsMenuState* state);
// Returns 1 (and clears the flag) if the user activated "Export diagnostics" on the Diagnostics tab.
int controls_menu_take_diagnostics_request(ControlsMenuState* state);
// Displays the diagnostics export outcome on the Diagnostics tab.
void controls_menu_set_diagnostics_result(ControlsMenuState* state, int ok, const char* exported_path);

// Four tabs: three over the same five roles (Keyboard rebindable), plus Diagnostics.
ScreenResult update_controls_menu(
    ControlsMenuState* state, KeyBindings* bindings, const KeyStates* keyStates, const PointerState* pointer,
    const UiFrame* ui, Language lang, const RawInputState* raw
);

void draw_controls_menu(
    const ControlsMenuState* state, const InputRouter* router, const KeyBindings* bindings, const PointerState* pointer,
    const UiFrame* ui, const ScreenGeometry* screen, Language lang, ResourceManager* rm
);

#endif /* CONTROLS_MENU_H */
