#include "test_helpers.h"
#include "all_unit.h"
#include "display.h"
#include "mat4.h"
#include "pointer.h"
#include "ui_keyboard.h"
#include "ui_layout.h"

#include <math.h>
#include <string.h>

#define ASSERT_NEAR(expected, actual, tol, msg)                                                                        \
    do {                                                                                                               \
        float _e = (expected);                                                                                         \
        float _a = (actual);                                                                                           \
        if (fabsf(_e - _a) > (tol)) {                                                                                  \
            printf("  FAIL: %s (expected %.4f, got %.4f)\n", (msg), _e, _a);                                           \
            return TEST_FAILED;                                                                                        \
        }                                                                                                              \
    } while (0)

int test_render_surface_to_virtual_and_scissor_roundtrip(void)
{
    float vx = 0.0f;
    float vy = 0.0f;

    // 16:9 exact (1920x1080)
    ASSERT_EQ(
        1,
        render_surface_to_virtual_2d(
            0.5f, 0.5f, 1920, 1080, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
            PERSPECTIVE_ASPECT_RATIO, &vx, &vy
        ),
        "16:9 center is inside active viewport"
    );
    ASSERT_NEAR(960.0f, vx, 0.5f, "16:9 center x");
    ASSERT_NEAR(540.0f, vy, 0.5f, "16:9 center y");

    ViewportRect sc = render_virtual_to_scissor(
        100.0f, 200.0f, 500.0f, 300.0f, 1920, 1080, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
        PERSPECTIVE_ASPECT_RATIO
    );
    ASSERT_EQ(100, sc.x, "16:9 scissor x");
    ASSERT_EQ(580, sc.y, "16:9 scissor bottom-left y (1080 - 500)");
    ASSERT_EQ(500, sc.width, "16:9 scissor width");
    ASSERT_EQ(300, sc.height, "16:9 scissor height");

    // Ultrawide 2560x1080 (pillarboxed: viewport x in [320, 2240])
    ASSERT_EQ(
        0,
        render_surface_to_virtual_2d(
            0.05f, 0.5f, 2560, 1080, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
            PERSPECTIVE_ASPECT_RATIO, &vx, &vy
        ),
        "ultrawide left pillarbox bar reports outside"
    );
    ASSERT_EQ(
        1,
        render_surface_to_virtual_2d(
            0.5f, 0.25f, 2560, 1080, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
            PERSPECTIVE_ASPECT_RATIO, &vx, &vy
        ),
        "ultrawide active viewport reports inside"
    );
    ASSERT_NEAR(960.0f, vx, 0.5f, "ultrawide center x maps to 960");
    ASSERT_NEAR(270.0f, vy, 0.5f, "ultrawide 0.25 y maps to 270");

    ViewportRect sc_wide = render_virtual_to_scissor(
        0.0f, 0.0f, 1920.0f, 1080.0f, 2560, 1080, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
        PERSPECTIVE_ASPECT_RATIO
    );
    ASSERT_EQ(320, sc_wide.x, "ultrawide full virtual rect starts at pillarbox x=320");
    ASSERT_EQ(0, sc_wide.y, "ultrawide scissor y=0");
    ASSERT_EQ(1920, sc_wide.width, "ultrawide scissor width=1920");
    ASSERT_EQ(1080, sc_wide.height, "ultrawide scissor height=1080");

    // 4:3 (1200x900) -> 2D vertical bounds are [-180, 1260] (height 1440)
    ASSERT_EQ(
        1,
        render_surface_to_virtual_2d(
            0.5f, 0.0f, 1200, 900, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
            PERSPECTIVE_ASPECT_RATIO, &vx, &vy
        ),
        "4:3 top edge is inside viewport"
    );
    ASSERT_NEAR(960.0f, vx, 0.5f, "4:3 center x");
    ASSERT_NEAR(-180.0f, vy, 0.5f, "4:3 top edge maps to -180");

    ViewportRect sc_43 = render_virtual_to_scissor(
        0.0f, 0.0f, 1920.0f, 1080.0f, 1200, 900, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
        PERSPECTIVE_ASPECT_RATIO
    );
    ASSERT_EQ(0, sc_43.x, "4:3 virtual 16:9 band x=0");
    ASSERT_EQ(1200, sc_43.width, "4:3 virtual 16:9 band full width");
    ASSERT(sc_43.height >= 674 && sc_43.height <= 676, "4:3 virtual 16:9 band height ~675px");

    // Degenerate zero dimensions fail safely
    ASSERT_EQ(
        0,
        render_surface_to_virtual_2d(
            0.5f, 0.5f, 0, 0, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO, PERSPECTIVE_ASPECT_RATIO,
            &vx, &vy
        ),
        "zero framebuffer returns 0"
    );
    ViewportRect sc_zero = render_virtual_to_scissor(
        10.0f, 10.0f, 0.0f, 50.0f, 1920, 1080, (float)VIRTUAL_WIDTH, (float)VIRTUAL_HEIGHT, MIN_ASPECT_RATIO,
        PERSPECTIVE_ASPECT_RATIO
    );
    ASSERT_EQ(0, sc_zero.width, "degenerate scissor width is 0");
    ASSERT_EQ(0, sc_zero.height, "degenerate scissor height is 0");

    return TEST_PASSED;
}

int test_pointer_latching_drag_slop_and_focus_reset(void)
{
    PointerState st;
    PointerInputBuffer buf;
    pointer_reset(&st);
    pointer_buffer_reset(&buf);

    // 1. Sub-tick quick touch tap (press + release before a single 50 Hz tick) must still emit clicked=1
    pointer_buffer_press(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_buffer_release(&buf, 0.502f, 0.502f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.pressed, "quick tap emits pressed");
    ASSERT_EQ(1, st.released, "quick tap emits released");
    ASSERT_EQ(1, st.clicked, "quick tap within slop emits clicked");
    ASSERT_EQ(0, st.down, "quick tap ends with down=0");

    // Next idle tick on touch clears active (touch never hovers)
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(0, st.active, "idle touch tick clears active");
    ASSERT_EQ(0, st.clicked, "clicked edge clears on next tick");

    // 2. Dragging past POINTER_TAP_SLOP_PX and returning to origin must NOT click on release
    pointer_buffer_press(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.down, "press sets down");
    ASSERT_EQ(0, st.dragging, "initial press is not dragging");

    pointer_buffer_move(&buf, 0.5f, 0.6f, POINTER_KIND_TOUCH); // +108 virtual px (> 18 px slop)
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.dragging, "large move enters dragging");
    ASSERT_NEAR(108.0f, st.delta_y, 1.0f, "delta_y tracks vertical drag");

    pointer_buffer_move(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH); // drag back to start
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.dragging, "dragging remains sticky after returning to origin");

    pointer_buffer_release(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.released, "drag ends with released=1");
    ASSERT_EQ(0, st.clicked, "dragged gesture must never emit clicked");

    // 3. Mouse moved guard + leave + cancel + wheel + clear_edges
    pointer_buffer_move(&buf, 0.25f, 0.25f, POINTER_KIND_MOUSE);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.active, "mouse move activates pointer");
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(0, st.moved, "stationary mouse keeps moved=0 so it never fights keyboard");

    pointer_buffer_move(&buf, 0.30f, 0.25f, POINTER_KIND_MOUSE);
    pointer_buffer_scroll(&buf, 96.0f);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(1, st.moved, "moving mouse sets moved=1");
    ASSERT_NEAR(96.0f, st.scroll_y, 0.1f, "wheel delta delivered for one tick");

    pointer_clear_edges(&st);
    ASSERT_NEAR(0.0f, st.scroll_y, 0.01f, "pointer_clear_edges clears scroll_y");

    pointer_buffer_press(&buf, 0.30f, 0.25f, POINTER_KIND_MOUSE);
    pointer_update(&st, &buf, 1920, 1080);
    pointer_buffer_cancel(&buf);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(0, st.down, "cancel clears down");
    ASSERT_EQ(0, st.clicked, "cancel never emits clicked");

    pointer_buffer_leave(&buf);
    pointer_update(&st, &buf, 1920, 1080);
    ASSERT_EQ(0, st.active, "mouse leave clears active");

    return TEST_PASSED;
}

int test_ui_button_scroll_list_and_tab_strip(void)
{
    // 1. Button press-inside / release-outside cancels click
    UiRect btn = {100.0f, 100.0f, 200.0f, 60.0f};
    PointerState ptr = {0};
    ptr.active = 1;
    ptr.kind = POINTER_KIND_MOUSE;
    ptr.start_x = 150.0f;
    ptr.start_y = 130.0f;
    ptr.x = 400.0f;
    ptr.y = 130.0f;
    ptr.clicked = 1;
    ASSERT_EQ(0, ui_button_interact(btn, &ptr, 1).clicked, "releasing outside button cancels click");

    ptr.x = 160.0f;
    ptr.y = 135.0f;
    ASSERT_EQ(1, ui_button_interact(btn, &ptr, 1).clicked, "pressing and releasing inside button fires click");
    ASSERT_EQ(0, ui_button_interact(btn, &ptr, 0).clicked, "disabled button never clicks");

    // Touch never hovers
    ptr.kind = POINTER_KIND_TOUCH;
    ptr.clicked = 0;
    ASSERT_EQ(0, ui_button_interact(btn, &ptr, 1).hovered, "touch pointer never reports hover");

    // 2. Scrollable list with 14 items in a 300px tall viewport (content = 14*50 + 13*10 = 830 -> max_scroll = 530)
    UiScrollListSpec spec = {
        .viewport = {100.0f, 200.0f, 500.0f, 300.0f},
        .item_count = 14,
        .row_height = 50.0f,
        .row_gap = 10.0f,
        .scrollbar_w = 16.0f,
    };
    UiScrollState scroll;
    memset(&scroll, 0, sizeof(scroll));
    ASSERT_NEAR(830.0f, ui_scroll_list_content_height(&spec), 0.1f, "list content height");
    ASSERT_NEAR(530.0f, ui_scroll_max_offset(830.0f, 300.0f), 0.1f, "max scroll offset");

    // Wheel scroll down by 120px inside viewport
    PointerState wheel = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 200.0f, .y = 300.0f, .scroll_y = 120.0f};
    ui_scroll_list_update(&scroll, &spec, &wheel);
    ASSERT_NEAR(120.0f, scroll.scroll_y, 0.1f, "wheel scrolls list down");

    // Touch drag upward (delta_y = -180) scrolls down further to 300, without clicking any row
    PointerState drag_start = {
        .active = 1,
        .kind = POINTER_KIND_TOUCH,
        .x = 200.0f,
        .y = 350.0f,
        .start_x = 200.0f,
        .start_y = 350.0f,
        .down = 1,
        .pressed = 1
    };
    ui_scroll_list_update(&scroll, &spec, &drag_start);
    PointerState drag_move = {
        .active = 1,
        .kind = POINTER_KIND_TOUCH,
        .x = 200.0f,
        .y = 170.0f,
        .start_x = 200.0f,
        .start_y = 350.0f,
        .delta_y = -180.0f,
        .down = 1,
        .dragging = 1
    };
    UiScrollListResult drag_res = ui_scroll_list_update(&scroll, &spec, &drag_move);
    ASSERT_NEAR(300.0f, scroll.scroll_y, 0.1f, "touch drag advances scroll_y");
    ASSERT_EQ(-1, drag_res.clicked_index, "drag never clicks a row");

    // Release drag, then click row 6 (top = 200 + 6*60 - 300 = 260, bottom = 310 -> inside viewport [200, 500])
    PointerState drag_end = {.active = 1, .kind = POINTER_KIND_TOUCH, .x = 200.0f, .y = 170.0f, .released = 1};
    ui_scroll_list_update(&scroll, &spec, &drag_end);

    PointerState tap_row6 = {
        .active = 1,
        .kind = POINTER_KIND_TOUCH,
        .x = 250.0f,
        .y = 280.0f,
        .start_x = 250.0f,
        .start_y = 280.0f,
        .clicked = 1
    };
    UiScrollListResult click_res = ui_scroll_list_update(&scroll, &spec, &tap_row6);
    ASSERT_EQ(6, click_res.clicked_index, "clicking scrolled row 6 hits exact item 6");

    // Clicking in scrollbar gutter must NOT click row 6
    PointerState tap_gutter = {
        .active = 1,
        .kind = POINTER_KIND_MOUSE,
        .x = 592.0f,
        .y = 280.0f,
        .start_x = 592.0f,
        .start_y = 280.0f,
        .clicked = 1
    };
    ASSERT_EQ(-1, ui_scroll_list_update(&scroll, &spec, &tap_gutter).clicked_index, "scrollbar gutter never hits row");

    // Ensure-visible brings last item (13) into view and clamps cleanly
    ui_scroll_list_ensure_visible(&scroll, &spec, 13);
    ASSERT_NEAR(530.0f, scroll.scroll_y, 0.1f, "ensure_visible(last) scrolls to max_scroll");
    ui_scroll_list_ensure_visible(&scroll, &spec, 0);
    ASSERT_NEAR(0.0f, scroll.scroll_y, 0.1f, "ensure_visible(0) scrolls back to top");

    // 3. Tab strip hits exact tab index
    UiTabStripSpec tabs = {.bounds = {100.0f, 40.0f, 650.0f, 60.0f}, .count = 6, .gap = 10.0f};
    UiRect tab4 = ui_tab_strip_item_rect(&tabs, 4);
    PointerState tap_tab4 = {
        .active = 1,
        .kind = POINTER_KIND_MOUSE,
        .x = tab4.x + tab4.w * 0.5f,
        .y = tab4.y + tab4.h * 0.5f,
        .start_x = tab4.x + tab4.w * 0.5f,
        .start_y = tab4.y + tab4.h * 0.5f,
        .clicked = 1,
    };
    ASSERT_EQ(4, ui_tab_strip_update(&tabs, &tap_tab4), "tab strip click returns exact tab index");

    return TEST_PASSED;
}

int test_ui_nav_and_spatial_focus(void)
{
    // 1. Every human pad speaks the same menu commands; the pause key steps back like Action 2.
    KeyStates keys = {0};
    keys.released[1][KEY_DOWN] = 1;
    keys.released[0][KEY_HOME] = 1;
    keys.released[1][KEY_PLUS] = 1;
    UiNav pad0 = ui_nav_from_pad(&keys, 0);
    ASSERT_EQ(0, pad0.down, "pad 1 does not see pad 2's DOWN");
    ASSERT_EQ(1, pad0.back, "the pause key reads as Back");
    UiNav any = ui_nav_from_any(&keys);
    ASSERT_EQ(1, any.down, "a shared screen sees pad 2's DOWN");
    ASSERT_EQ(1, any.next_tab, "strafe right turns to the next tab");
    ASSERT_EQ(UI_DIR_DOWN, (int)ui_nav_dir(&any), "the direction asked for is DOWN");
    keys.released[2][KEY_UP] = 1; // the phantom CONTROL_AI row is never a pad
    ASSERT_EQ(0, ui_nav_from_any(&keys).up, "the AI row never drives a menu");

    // 2. Spatial focus over a 2x2 grid with a wide button beneath it:
    //    [0][1]
    //    [2][3]
    //    [  4  ]   and a disabled [5] to the right of 1.
    UiFocusItem items[6] = {
        {{100.0f, 100.0f, 200.0f, 60.0f}, 1}, {{320.0f, 100.0f, 200.0f, 60.0f}, 1},
        {{100.0f, 180.0f, 200.0f, 60.0f}, 1}, {{320.0f, 180.0f, 200.0f, 60.0f}, 1},
        {{100.0f, 300.0f, 420.0f, 60.0f}, 1}, {{540.0f, 100.0f, 200.0f, 60.0f}, 0},
    };
    ASSERT_EQ(1, ui_focus_neighbor(items, 6, 0, UI_DIR_RIGHT), "RIGHT crosses the row");
    ASSERT_EQ(2, ui_focus_neighbor(items, 6, 0, UI_DIR_DOWN), "DOWN stays in the column");
    ASSERT_EQ(3, ui_focus_neighbor(items, 6, 1, UI_DIR_DOWN), "DOWN from the right column stays right");
    ASSERT_EQ(4, ui_focus_neighbor(items, 6, 3, UI_DIR_DOWN), "DOWN from the grid reaches the wide button");
    ASSERT_EQ(0, ui_focus_neighbor(items, 6, 0, UI_DIR_UP), "nothing above: focus stays");
    ASSERT_EQ(1, ui_focus_neighbor(items, 6, 1, UI_DIR_RIGHT), "a disabled item never takes focus");
    ASSERT_EQ(3, ui_focus_neighbor(items, 6, 2, UI_DIR_RIGHT), "RIGHT on the lower row stays on the lower row");

    // An item in the beam beats a nearer one outside it: from the wide button, UP picks within its span.
    UiFocusItem beam[3] = {
        {{100.0f, 400.0f, 120.0f, 60.0f}, 1}, // current
        {{300.0f, 340.0f, 120.0f, 40.0f}, 1}, // close but off to the side
        {{110.0f, 200.0f, 120.0f, 60.0f}, 1}, // farther but straight above
    };
    ASSERT_EQ(2, ui_focus_neighbor(beam, 3, 0, UI_DIR_UP), "UP prefers the item straight above");

    // An item beside the current one is never "below" it, however close: the Season setup's chosen club
    // row sits level with the preset pills, and DOWN from a preset must reach the next pill row instead.
    UiFocusItem beside[3] = {
        {{720.0f, 162.0f, 204.0f, 58.0f}, 1}, // preset pill
        {{104.0f, 200.0f, 520.0f, 54.0f}, 1}, // club list row, level with it and to the left
        {{1052.0f, 276.0f, 358.0f, 54.0f}, 1}, // the next row of pills
    };
    ASSERT_EQ(2, ui_focus_neighbor(beside, 3, 0, UI_DIR_DOWN), "DOWN skips an item level with the current one");
    ASSERT_EQ(1, ui_focus_neighbor(beside, 3, 0, UI_DIR_LEFT), "LEFT reaches the item beside it");

    // 3. A scroll pane consumes steps until its edge, then lets focus go (content 220 in a 100 view: max 120).
    UiScrollState scroll = {0};
    int moved = ui_scroll_pane_step(&scroll, 100.0f, 220.0f, UI_DIR_UP, 60.0f);
    ASSERT_EQ(0, moved, "at the top, UP is not consumed");
    moved = ui_scroll_pane_step(&scroll, 100.0f, 220.0f, UI_DIR_DOWN, 60.0f);
    ASSERT_EQ(1, moved, "DOWN scrolls");
    moved = ui_scroll_pane_step(&scroll, 100.0f, 220.0f, UI_DIR_DOWN, 90.0f);
    ASSERT_EQ(1, moved, "DOWN scrolls to the end");
    ASSERT_NEAR(120.0f, scroll.scroll_y, 0.1f, "scrolling clamps at the end of the content");
    moved = ui_scroll_pane_step(&scroll, 100.0f, 220.0f, UI_DIR_DOWN, 60.0f);
    ASSERT_EQ(0, moved, "at the end, DOWN is not consumed");
    UiScrollState fits = {0};
    moved = ui_scroll_pane_step(&fits, 100.0f, 80.0f, UI_DIR_DOWN, 60.0f);
    ASSERT_EQ(0, moved, "content that fits never scrolls");

    return TEST_PASSED;
}

// --- The on-screen keyboard types a name the way a physical keyboard would ---

static int keyboard_key_for(const UiKeyboard* kb, const char* label)
{
    for (int k = 0; k < UI_KEYBOARD_KEY_COUNT; k++) {
        if (strcmp(ui_keyboard_key_label(kb, k), label) == 0) return k;
    }
    return -1;
}

static void keyboard_type(UiKeyboard* kb, int key, char* buf, size_t size)
{
    RawInputState out;
    ui_keyboard_press(kb, key, &out);
    if (raw_input_edit_text(buf, size, 18, &out)) ui_keyboard_follow_text(kb, buf);
}

int test_ui_keyboard_types_names_like_a_physical_keyboard(void)
{
    UiKeyboard kb;
    char name[32] = "";
    ui_keyboard_open(&kb, 1, name);
    ASSERT_EQ(1, kb.visible, "the keyboard comes up");
    ASSERT(ui_keyboard_key_is_ok(kb.focus), "focus opens on Done, so an unchanged name is one press away");
    ASSERT_EQ(1, kb.shift, "an empty name starts with a capital");

    // Every key sits on the panel and no two overlap, so the arrows and a finger find each one.
    const UiRect panel = ui_keyboard_rect();
    for (int a = 0; a < UI_KEYBOARD_KEY_COUNT; a++) {
        const UiRect r = ui_keyboard_key_rect(a);
        ASSERT(r.x >= panel.x && r.y >= panel.y && r.x + r.w <= panel.x + panel.w, "key inside the panel");
        ASSERT(r.y + r.h <= panel.y + panel.h, "key inside the panel's height");
        for (int b = a + 1; b < UI_KEYBOARD_KEY_COUNT; b++) {
            const UiRect q = ui_keyboard_key_rect(b);
            const int apart = r.x + r.w <= q.x || q.x + q.w <= r.x || r.y + r.h <= q.y || q.y + q.h <= r.y;
            ASSERT(apart, "keys never overlap");
        }
    }

    // "Ähtäri-Ö": a capital to start, lower case after it, a capital again after the hyphen.
    keyboard_type(&kb, keyboard_key_for(&kb, "\xC3\x84"), name, sizeof(name));
    ASSERT_STR_EQ("\xC3\x84", name, "the first letter is a capital");
    ASSERT_EQ(0, kb.shift, "Shift is one letter long");
    const char* rest[] = {"h", "t", "\xC3\xA4", "r", "i", "-"};
    for (size_t i = 0; i < sizeof(rest) / sizeof(rest[0]); i++) {
        keyboard_type(&kb, keyboard_key_for(&kb, rest[i]), name, sizeof(name));
    }
    ASSERT_EQ(1, kb.shift, "a hyphen starts a new word");
    keyboard_type(&kb, keyboard_key_for(&kb, "\xC3\x96"), name, sizeof(name));
    ASSERT_STR_EQ("\xC3\x84ht\xC3\xA4ri-\xC3\x96", name, "Nordic letters and the hyphen type as written");

    // Erase takes a whole Nordic letter; Done is Enter.
    keyboard_type(&kb, keyboard_key_for(&kb, i18n_get(STR_KEYBOARD_ERASE)), name, sizeof(name));
    ASSERT_STR_EQ("\xC3\x84ht\xC3\xA4ri-", name, "Erase removes the last letter, whole");
    RawInputState out;
    ui_keyboard_press(&kb, keyboard_key_for(&kb, i18n_get(STR_KEYBOARD_DONE)), &out);
    ASSERT_EQ(1, out.confirm_pressed, "Done confirms the name like Enter");
    return TEST_PASSED;
}

// --- The verbs every menu screen composes ---

int test_ui_screen_verbs_choose_step_lists_and_name_the_typist(void)
{
    // 1. The shared pause key steps back on every pad's screen, though it is recorded on pad 0 alone.
    KeyStates keys = {0};
    keys.released[0][KEY_HOME] = 1;
    ASSERT_EQ(1, ui_nav_from_pad(&keys, 1).back, "pad 2's screen hears the pause key as Back");
    keys.released[0][KEY_HOME] = 0;
    keys.released[0][KEY_1] = 1;
    ASSERT_EQ(0, ui_nav_from_pad(&keys, 1).back, "pad 1's Action 2 is not pad 2's");

    // 2. One physical device's commands, from its own row in the router; a device not present says nothing.
    InputRouter router;
    input_router_init(&router);
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    router.released[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 1;
    router.released[INPUT_SRC_GAMEPAD_0][KEY_HOME] = 1;
    router.released[INPUT_SRC_GAMEPAD_1][KEY_2] = 1;
    const UiNav gp = ui_nav_from_source(&router, INPUT_SRC_GAMEPAD_0);
    ASSERT_EQ(1, gp.right, "the gamepad's own Right");
    ASSERT_EQ(1, gp.back, "its Start steps back");
    ASSERT_EQ(0, ui_nav_from_source(&router, INPUT_SRC_GAMEPAD_1).confirm, "an absent device says nothing");

    // 3. The chosen control: what a click hits, else the focused one on Action 1; never a disabled one.
    const UiFocusItem items[3] = {
        {{100.0f, 100.0f, 200.0f, 60.0f}, 1},
        {{100.0f, 200.0f, 200.0f, 60.0f}, 1},
        {{100.0f, 300.0f, 200.0f, 60.0f}, 0},
    };
    int focus = 0;
    PointerState hover = {.active = 1, .kind = POINTER_KIND_MOUSE, .x = 150.0f, .y = 230.0f, .moved = 1};
    ASSERT_EQ(-1, ui_focus_chosen(items, 3, &hover, NULL, &focus), "hovering chooses nothing");
    ASSERT_EQ(1, focus, "hovering moves focus");
    PointerState click = {
        .active = 1,
        .kind = POINTER_KIND_TOUCH,
        .x = 150.0f,
        .y = 130.0f,
        .start_x = 150.0f,
        .start_y = 130.0f,
        .clicked = 1,
        .released = 1
    };
    ASSERT_EQ(0, ui_focus_chosen(items, 3, &click, NULL, &focus), "a click chooses what it hits");
    ASSERT_EQ(0, focus, "and lands focus there");
    const UiNav confirm = {.confirm = 1};
    focus = 1;
    ASSERT_EQ(1, ui_focus_chosen(items, 3, NULL, &confirm, &focus), "Action 1 chooses the focused control");
    focus = 2;
    ASSERT_EQ(-1, ui_focus_chosen(items, 3, NULL, &confirm, &focus), "a disabled control is never chosen");
    PointerState click_disabled = click;
    click_disabled.y = click_disabled.start_y = 330.0f;
    focus = 0;
    ASSERT_EQ(-1, ui_focus_chosen(items, 3, &click_disabled, NULL, &focus), "nor clicked");

    // 4. A list that chooses keeps Up and Down, and never wraps.
    int selected = 0;
    ASSERT_EQ(1, ui_list_step(&selected, 3, UI_DIR_UP), "Up is the list's even at its top");
    ASSERT_EQ(0, selected, "and does nothing there");
    ui_list_step(&selected, 3, UI_DIR_DOWN);
    ui_list_step(&selected, 3, UI_DIR_DOWN);
    ASSERT_EQ(1, ui_list_step(&selected, 3, UI_DIR_DOWN), "Down is the list's at its end");
    ASSERT_EQ(2, selected, "and stays on the last row");
    ASSERT_EQ(0, ui_list_step(&selected, 3, UI_DIR_LEFT), "Left and Right move focus off the list");

    // 5. A list takes every click inside it, a click between its rows too; one outside is not its.
    const UiScrollListSpec spec = {
        .viewport = {0.0f, 100.0f, 300.0f, 100.0f}, .item_count = 2, .row_height = 30.0f, .row_gap = 10.0f
    };
    UiScrollState list_scroll = {0};
    PointerState gap = click;
    gap.x = gap.start_x = 50.0f;
    gap.y = gap.start_y = 135.0f; // between the rows
    UiScrollListResult res = ui_scroll_list_update(&list_scroll, &spec, &gap);
    ASSERT_EQ(1, res.took_click, "a click between the rows is the list's");
    ASSERT_EQ(-1, res.clicked_index, "and chooses no row");
    gap.y = gap.start_y = 115.0f;
    ASSERT_EQ(0, ui_scroll_list_update(&list_scroll, &spec, &gap).clicked_index, "a click on a row chooses it");
    gap.y = gap.start_y = 230.0f;
    ASSERT_EQ(0, ui_scroll_list_update(&list_scroll, &spec, &gap).took_click, "a click below the list is not its");

    // 6. Whoever opens a name field types into it: the on-screen keyboard is for those without a keyboard.
    PointerState mouse_click = click;
    mouse_click.kind = POINTER_KIND_MOUSE;
    ASSERT_EQ(0, ui_keyboard_wanted(&mouse_click, INPUT_DEVICE_GAMEPAD), "a mouse click types on the keyboard");
    ASSERT_EQ(1, ui_keyboard_wanted(&click, INPUT_DEVICE_KEYBOARD), "a tap brings up the on-screen keyboard");
    ASSERT_EQ(0, ui_keyboard_wanted(NULL, INPUT_DEVICE_KEYBOARD), "a keyboard's Action 1 types on it");
    ASSERT_EQ(1, ui_keyboard_wanted(NULL, INPUT_DEVICE_GAMEPAD), "a gamepad's Action 1 brings it up");
    ASSERT_EQ(1, ui_keyboard_wanted(&hover, INPUT_DEVICE_TOUCH), "the touch pad's Action 1 brings it up");

    // 7. The back button, at its one place.
    ASSERT_EQ(
        1,
        ui_back_clicked(&(PointerState){.active = 1,
                                        .kind = POINTER_KIND_TOUCH,
                                        .x = 100.0f,
                                        .y = 60.0f,
                                        .start_x = 100.0f,
                                        .start_y = 60.0f,
                                        .clicked = 1}),
        "a click on the back button"
    );
    ASSERT_EQ(0, ui_back_clicked(&click), "a click elsewhere");
    return TEST_PASSED;
}
