#include "test_helpers.h"
#include "all_unit.h"
#include "display.h"
#include "screen.h"
#include "pointer.h"
#include "ui_keyboard.h"
#include "ui_layout.h"
#include "ui_scaffold.h"
#include "ui_metrics.h"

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

int test_screen_design_frame_fills_every_surface(void)
{
    // 16:9 is the design itself, whatever its size or pixel ratio; at 1080p a unit is a reference pixel.
    const ScreenSurface wide_screens[] = {
        {1920, 1080, 1.0f, {0}}, {1280, 720, 1.0f, {0}}, {2560, 1440, 2.0f, {0}}, {3840, 2160, 2.0f, {0}}
    };
    for (int i = 0; i < 4; i++) {
        const ScreenGeometry s = screen_geometry(wide_screens[i]);
        ASSERT(s.frame.x == 0.0f && s.frame.y == 0.0f, "16:9 starts at the design's corner, exactly");
        ASSERT(s.frame.w == 1920.0f && s.frame.h == 1080.0f, "and is the design's size, exactly");
    }
    ASSERT_NEAR(1.0f, screen_geometry(wide_screens[0]).reference_per_unit, 1e-6f, "1080p: one unit, one reference px");
    ASSERT_NEAR(1.0f, screen_geometry(wide_screens[3]).reference_per_unit, 1e-6f, "4K at 200% looks like 1080p");

    // A wider or a taller picture shows more round the design, which stays whole and centred.
    const ScreenGeometry ultrawide = screen_geometry((ScreenSurface){2560, 1080, 1.0f, {0}});
    ASSERT_NEAR(-320.0f, ultrawide.frame.x, 1e-3f, "ultrawide: 320 units before the design");
    ASSERT_NEAR(2560.0f, ultrawide.frame.w, 1e-3f, "and as many after it");
    ASSERT_NEAR(1080.0f, ultrawide.frame.h, 1e-3f, "at the design's height");
    const ScreenGeometry four_three = screen_geometry((ScreenSurface){1600, 1200, 1.0f, {0}});
    ASSERT_NEAR(-180.0f, four_three.frame.y, 1e-3f, "4:3: 180 units above the design");
    ASSERT_NEAR(1440.0f, four_three.frame.h, 1e-3f, "1440 tall at 1920 wide");

    // What the device covers is outside the design, never outside the picture.
    const ScreenGeometry notched = screen_geometry((ScreenSurface){2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}});
    ASSERT_NEAR(2424.0f / 1080.0f, notched.frame.w / notched.frame.h, 1e-4f, "the picture is the whole surface");
    ASSERT(notched.safe.x <= 0.0f, "the design starts inside the safe area");
    ASSERT_NEAR(
        40.0f, (notched.safe.x - notched.frame.x) * notched.reference_per_unit, 1e-2f, "40 reference px are covered"
    );
    ASSERT_NEAR(
        960.0f, notched.safe.x + 0.5f * notched.safe.w, 1e-2f,
        "the design is centred in what is left, not in the picture"
    );

    // Facts a host cannot mean: no size, no ratio, insets that leave nothing.
    const ScreenGeometry zero = screen_geometry((ScreenSurface){0, 0, 0.0f, {0}});
    ASSERT_NEAR(PERSPECTIVE_ASPECT_RATIO, zero.aspect, 1e-5f, "a minimised window is a 16:9 picture");
    ASSERT_NEAR(1.0f, zero.surface.px_per_reference, 1e-5f, "a missing pixel ratio counts as 1");
    const ScreenGeometry absurd = screen_geometry((ScreenSurface){800, 600, 1.0f, {900.0f, 0.0f, 0.0f, 0.0f}});
    ASSERT_NEAR(absurd.frame.w, absurd.safe.w, 1e-3f, "insets that leave nothing are not believed");
    return TEST_PASSED;
}

int test_screen_readable_frame_keeps_a_unit_from_looking_small(void)
{
    // Where the design is readable already, the readable frame is the design frame.
    const ScreenGeometry desktop = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    const ScreenGeometry same = screen_readable(&desktop, 0.6875f);
    ASSERT_NEAR(1920.0f, same.frame.w, 1e-3f, "a desktop keeps its 1920 units");
    ASSERT_NEAR(1.0f, same.reference_per_unit, 1e-6f, "at their size");

    // A phone: the unit keeps the least size and there are fewer of them, counted from the picture's corner.
    const ScreenGeometry phone = screen_geometry((ScreenSurface){2424, 1080, 2.625f, {40.0f, 0.0f, 0.0f, 0.0f}});
    ASSERT(phone.reference_per_unit < 0.4f, "the design fitted to a phone is unreadable");
    const ScreenGeometry in_hand = screen_readable(&phone, 0.6875f);
    ASSERT_NEAR(0.6875f, in_hand.reference_per_unit, 1e-6f, "a unit holds the least size");
    ASSERT_NEAR(2424.0f / 2.625f / 0.6875f, in_hand.frame.w, 0.01f, "so the picture is about 1343 units wide");
    ASSERT_NEAR(1080.0f / 2.625f / 0.6875f, in_hand.frame.h, 0.01f, "and 598 tall");
    ASSERT(in_hand.frame.x == 0.0f && in_hand.frame.y == 0.0f, "from its corner");
    ASSERT_NEAR(40.0f / 0.6875f, in_hand.safe.x, 1e-3f, "clear of the camera hole");
    ASSERT_NEAR(in_hand.frame.w, in_hand.safe.x + in_hand.safe.w, 1e-3f, "to the far edge");
    return TEST_PASSED;
}

// Where a point of the 3D view (x right, y up, at depth 1 ahead) lands in the picture, from -1 to 1.
static void project(const ScreenGeometry* screen, float x, float y, float* out_x, float* out_y)
{
    const Vector3D p = mat4_transform_point(screen_projection(screen, 0.2f, 500.0f), (Vector3D){x, y, -1.0f});
    *out_x = p.x;
    *out_y = p.y;
}

int test_screen_projection_is_composed_for_the_view(void)
{
    float x = 0.0f;
    float y = 0.0f;
    const float tall = tanf(0.5f * PERSPECTIVE_FOV_Y_DEGREES * 3.14159265358979323846f / 180.0f);
    const float broad = tall * PERSPECTIVE_ASPECT_RATIO;

    // 16:9 and wider keep the height; a narrower picture keeps the breadth.
    const ScreenGeometry desktop = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    project(&desktop, broad, tall, &x, &y);
    ASSERT_NEAR(1.0f, x, 1e-4f, "16:9: the breadth reaches the edge");
    ASSERT_NEAR(1.0f, y, 1e-4f, "and the height the top");
    const ScreenGeometry ultrawide = screen_geometry((ScreenSurface){2560, 1080, 1.0f, {0}});
    project(&ultrawide, broad, tall, &x, &y);
    ASSERT(x < 0.8f, "ultrawide shows more at the sides");
    ASSERT_NEAR(1.0f, y, 1e-4f, "at the same height");
    const ScreenGeometry four_three = screen_geometry((ScreenSurface){1600, 1200, 1.0f, {0}});
    project(&four_three, broad, tall, &x, &y);
    ASSERT_NEAR(1.0f, x, 1e-4f, "4:3 keeps the breadth");
    ASSERT_NEAR(0.75f, y, 1e-4f, "and shows more above and below");

    // Upright, the angle stops opening before the field bends: the breadth gives way instead.
    const ScreenGeometry upright = screen_geometry((ScreenSurface){1080, 2424, 2.625f, {0}});
    project(&upright, 0.0f, tanf(0.5f * PERSPECTIVE_WIDEST_FOV_Y_DEGREES * 3.14159265f / 180.0f), &x, &y);
    ASSERT_NEAR(1.0f, y, 1e-4f, "the widest angle fills an upright phone");

    // A view that leaves the picture's lower third to something else: the camera looks at the view's middle, the view
    // keeps its own angles, and what lies below continues the same plane.
    ScreenGeometry covered = desktop;
    covered.view.h = 720.0f;
    project(&covered, 0.0f, 0.0f, &x, &y);
    ASSERT_NEAR(0.0f, x, 1e-5f, "the axis stays in the middle across");
    ASSERT_NEAR(1.0f - 720.0f / 1080.0f, y, 1e-5f, "and rises to the view's middle");
    project(&covered, 0.0f, tall, &x, &y);
    ASSERT_NEAR(1.0f, y, 1e-4f, "the view's top is the picture's top");
    return TEST_PASSED;
}

int test_screen_point_and_scissor_roundtrip(void)
{
    float vx = 0.0f;
    float vy = 0.0f;

    const ScreenGeometry exact = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    ASSERT_EQ(1, screen_point_to_frame(&exact, 0.5f, 0.5f, &vx, &vy), "the middle is inside the picture");
    ASSERT_NEAR(960.0f, vx, 0.5f, "16:9 center x");
    ASSERT_NEAR(540.0f, vy, 0.5f, "16:9 center y");
    ASSERT_EQ(0, screen_point_to_frame(&exact, 1.1f, 0.5f, &vx, &vy), "past the edge is outside it");

    ViewportRect sc = screen_frame_to_scissor(&exact, 100.0f, 200.0f, 500.0f, 300.0f);
    ASSERT_EQ(100, sc.x, "16:9 scissor x");
    ASSERT_EQ(580, sc.y, "16:9 scissor bottom-left y (1080 - 500)");
    ASSERT_EQ(500, sc.width, "16:9 scissor width");
    ASSERT_EQ(300, sc.height, "16:9 scissor height");

    // The design on an ultrawide starts 320 pixels in; its scissor is that part of the picture.
    const ScreenGeometry wide = screen_geometry((ScreenSurface){2560, 1080, 1.0f, {0}});
    ASSERT_EQ(1, screen_point_to_frame(&wide, 0.05f, 0.5f, &vx, &vy), "the room beside the design is picture too");
    ASSERT(vx < 0.0f, "before the design's corner");
    sc = screen_frame_to_scissor(&wide, 0.0f, 0.0f, 1920.0f, 1080.0f);
    ASSERT_EQ(320, sc.x, "the design starts at 320");
    ASSERT_EQ(1920, sc.width, "and is 1920 wide");
    sc = screen_frame_to_scissor(&exact, -50.0f, -50.0f, 100.0f, 100.0f);
    ASSERT_EQ(50, sc.width, "a scissor is clipped to the picture");

    // A point of the frame and back: where a tool presses to touch it lands on it, in either frame.
    const ScreenGeometry upright = screen_geometry((ScreenSurface){1080, 2424, 2.625f, {0.0f, 40.0f, 0.0f, 0.0f}});
    const ScreenGeometry readable = screen_readable(&upright, 0.6875f);
    const ScreenGeometry* screens[] = {&exact, &wide, &upright, &readable};
    for (int i = 0; i < 4; i++) {
        float nx = 0.0f;
        float ny = 0.0f;
        screen_frame_to_point(screens[i], 500.5f, 1000.25f, &nx, &ny);
        ASSERT_EQ(1, screen_point_to_frame(screens[i], nx, ny, &vx, &vy), "a frame point maps inside the picture");
        ASSERT_NEAR(500.5f, vx, 0.01f, "frame x survives the round trip");
        ASSERT_NEAR(1000.25f, vy, 0.01f, "frame y survives the round trip");
    }

    // Degenerate zero dimensions fail safely
    const ScreenGeometry zero = screen_geometry((ScreenSurface){0, 0, 1.0f, {0}});
    ASSERT_EQ(0, screen_point_to_frame(&zero, 0.5f, 0.5f, &vx, &vy), "zero framebuffer returns 0");
    ViewportRect sc_zero = screen_frame_to_scissor(&exact, 10.0f, 10.0f, 0.0f, 50.0f);
    ASSERT_EQ(0, sc_zero.width, "degenerate scissor width is 0");
    ASSERT_EQ(0, sc_zero.height, "degenerate scissor height is 0");

    return TEST_PASSED;
}

int test_pointer_tap_slop_never_under_a_finger(void)
{
    // The desktop keeps its slop in units; a phone, where 18 units are 5 CSS px, gets Android's 8 dp.
    const ScreenGeometry desktop = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    ASSERT_NEAR(POINTER_TAP_SLOP_PX, pointer_tap_slop(&desktop), 1e-4f, "a 1080p desktop keeps its slop");
    const ScreenGeometry phone = screen_geometry((ScreenSurface){1439, 1079, 2.625f, {0}});
    ASSERT_NEAR(
        POINTER_TAP_SLOP_REFERENCE_PX, pointer_tap_slop(&phone) * phone.reference_per_unit, 1e-3f,
        "a phone's slop is 8 reference px"
    );

    // A wobble of 6 CSS px on the phone, 21 units, is still a tap.
    PointerState st;
    PointerInputBuffer buf;
    pointer_reset(&st);
    pointer_buffer_reset(&buf);
    const float wobble = 6.0f / phone.reference_per_unit / (float)VIRTUAL_WIDTH;
    pointer_buffer_press(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, &phone);
    pointer_buffer_release(&buf, 0.5f + wobble, 0.5f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, &phone);
    ASSERT_EQ(1, st.clicked, "a finger's 6 px wobble on a phone is a tap");
    return TEST_PASSED;
}

int test_ui_metrics_floors_leave_the_desktop_and_lift_the_phone(void)
{
    // A 1080p desktop: its floors (caption 12.2 to title 26.6 units) sit under the sizes each role is drawn at today,
    // so floors change nothing there. A 14 sp body is 15.5 units of full height.
    const ScreenGeometry desktop = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    const UiMetrics at_desk = ui_metrics(&desktop, UI_POINTER_FINE);
    ASSERT_NEAR(14.0f * UI_FONT_HEIGHT_PER_EM, at_desk.text_floor[UI_TEXT_BODY], 1e-3f, "desktop body floor is 15.5");
    ASSERT_NEAR(
        19.0f, ui_text_size(&at_desk, UI_TEXT_CAPTION, 19.0f).units, 1e-4f, "the smallest desktop caption stays"
    );
    ASSERT_NEAR(34.0f, ui_text_size(&at_desk, UI_TEXT_BODY, 34.0f).units, 1e-4f, "desktop body text stays");
    ASSERT_NEAR(68.0f, ui_text_size(&at_desk, UI_TEXT_TITLE, 68.0f).units, 1e-4f, "desktop titles stay");
    ASSERT_NEAR(44.0f, ui_target_size(&at_desk, 44.0f), 1e-4f, "a mouse keeps a 44-unit button");

    // The Pixel 9a held sideways (548 CSS px of picture): a 19-unit caption would be 5.4 reference px; it rises to
    // 11 sp, and body text to 14 sp, while a title already larger than its floor keeps its design.
    const ScreenGeometry phone = screen_geometry((ScreenSurface){1439, 1079, 2.625f, {0}});
    const UiMetrics in_hand = ui_metrics(&phone, UI_POINTER_COARSE);
    ASSERT_NEAR(
        11.0f * UI_FONT_HEIGHT_PER_EM, ui_text_size(&in_hand, UI_TEXT_CAPTION, 19.0f).units * phone.reference_per_unit,
        1e-3f, "a phone's caption looks 11 sp"
    );
    ASSERT_NEAR(
        14.0f * UI_FONT_HEIGHT_PER_EM, ui_text_size(&in_hand, UI_TEXT_BODY, 34.0f).units * phone.reference_per_unit,
        1e-3f, "a phone's body text looks 14 sp"
    );
    ASSERT_NEAR(
        120.0f, ui_text_size(&in_hand, UI_TEXT_TITLE, 120.0f).units, 1e-4f, "a title above its floor keeps its size"
    );
    ASSERT_NEAR(
        44.0f, ui_target_size(&in_hand, 44.0f) * phone.reference_per_unit, 1e-3f, "a finger's target is 44 reference px"
    );
    const UiMetrics with_mouse = ui_metrics(&phone, UI_POINTER_FINE);
    ASSERT(
        ui_target_size(&with_mouse, 44.0f) < ui_target_size(&in_hand, 44.0f),
        "a mouse on the same screen needs less than a finger"
    );

    // An empty screen has no size for the eye: designs pass unchanged.
    const ScreenGeometry none = screen_geometry((ScreenSurface){0, 0, 1.0f, {0}});
    const UiMetrics nothing = ui_metrics(&none, UI_POINTER_COARSE);
    ASSERT_NEAR(19.0f, ui_text_size(&nothing, UI_TEXT_CAPTION, 19.0f).units, 1e-4f, "an empty screen keeps the design");
    return TEST_PASSED;
}

int test_pointer_latching_drag_slop_and_focus_reset(void)
{
    const ScreenGeometry desktop = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    PointerState st;
    PointerInputBuffer buf;
    pointer_reset(&st);
    pointer_buffer_reset(&buf);

    // 1. Sub-tick quick touch tap (press + release before a single 50 Hz tick) must still emit clicked=1
    pointer_buffer_press(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_buffer_release(&buf, 0.502f, 0.502f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.pressed, "quick tap emits pressed");
    ASSERT_EQ(1, st.released, "quick tap emits released");
    ASSERT_EQ(1, st.clicked, "quick tap within slop emits clicked");
    ASSERT_EQ(0, st.down, "quick tap ends with down=0");

    // Next idle tick on touch clears active (touch never hovers)
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(0, st.active, "idle touch tick clears active");
    ASSERT_EQ(0, st.clicked, "clicked edge clears on next tick");

    // 2. Dragging past POINTER_TAP_SLOP_PX and returning to origin must NOT click on release
    pointer_buffer_press(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.down, "press sets down");
    ASSERT_EQ(0, st.dragging, "initial press is not dragging");

    pointer_buffer_move(&buf, 0.5f, 0.6f, POINTER_KIND_TOUCH); // +108 virtual px (> 18 px slop)
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.dragging, "large move enters dragging");
    ASSERT_NEAR(108.0f, st.delta_y, 1.0f, "delta_y tracks vertical drag");

    pointer_buffer_move(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH); // drag back to start
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.dragging, "dragging remains sticky after returning to origin");

    pointer_buffer_release(&buf, 0.5f, 0.5f, POINTER_KIND_TOUCH);
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.released, "drag ends with released=1");
    ASSERT_EQ(0, st.clicked, "dragged gesture must never emit clicked");

    // 3. Mouse moved guard + leave + cancel + wheel + clear_edges
    pointer_buffer_move(&buf, 0.25f, 0.25f, POINTER_KIND_MOUSE);
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.active, "mouse move activates pointer");
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(0, st.moved, "stationary mouse keeps moved=0 so it never fights keyboard");

    pointer_buffer_move(&buf, 0.30f, 0.25f, POINTER_KIND_MOUSE);
    pointer_buffer_scroll(&buf, 96.0f);
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(1, st.moved, "moving mouse sets moved=1");
    ASSERT_NEAR(96.0f, st.scroll_y, 0.1f, "wheel delta delivered for one tick");

    pointer_clear_edges(&st);
    ASSERT_NEAR(0.0f, st.scroll_y, 0.01f, "pointer_clear_edges clears scroll_y");

    pointer_buffer_press(&buf, 0.30f, 0.25f, POINTER_KIND_MOUSE);
    pointer_update(&st, &buf, &desktop);
    pointer_buffer_cancel(&buf);
    pointer_update(&st, &buf, &desktop);
    ASSERT_EQ(0, st.down, "cancel clears down");
    ASSERT_EQ(0, st.clicked, "cancel never emits clicked");

    pointer_buffer_leave(&buf);
    pointer_update(&st, &buf, &desktop);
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
        if (strcmp(ui_keyboard_key_label(kb, k, LANG_FI), label) == 0) return k;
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
    ui_keyboard_reset(&kb, name);
    ASSERT(ui_keyboard_key_is_ok(kb.focus), "focus opens on Done, so an unchanged name is one press away");
    ASSERT_EQ(1, kb.shift, "an empty name starts with a capital");

    // Every key sits on the panel and no two overlap, on desktop and narrow phones alike.
    const ScreenSurface surfaces[3] = {
        {1920, 1080, 1.0f, {0}},
        {1080, 2424, 2.625f, {0, 40, 0, 0}},
        {750, 1334, 2.0f, {0}},
    };
    const UiPointerPrecision precs[3] = {UI_POINTER_FINE, UI_POINTER_COARSE, UI_POINTER_COARSE};
    for (int s = 0; s < 3; s++) {
        const ScreenGeometry g = screen_geometry(surfaces[s]);
        const ScreenGeometry r = screen_readable(&g, ui_least_unit(precs[s]));
        const UiFrame f = ui_frame(&r, precs[s]);
        const UiKeyboardLayout kl = ui_keyboard_layout(&f);
        const UiRect panel = kl.panel;
        ASSERT(panel.x >= f.safe.x - 0.01f && panel.y >= f.safe.y - 0.01f, "keyboard inside safe area");
        ASSERT(
            panel.x + panel.w <= f.safe.x + f.safe.w + 0.01f && panel.y + panel.h <= f.safe.y + f.safe.h + 0.01f,
            "keyboard stays inside safe area"
        );
        for (int a = 0; a < UI_KEYBOARD_KEY_COUNT; a++) {
            const UiRect kr = kl.key[a];
            ASSERT(kr.x >= panel.x - 0.01f && kr.y >= panel.y - 0.01f, "key inside the panel");
            ASSERT(kr.x + kr.w <= panel.x + panel.w + 0.01f && kr.y + kr.h <= panel.y + panel.h + 0.01f, "key fits");
            ASSERT(kr.h >= f.metrics.target_floor - 0.01f, "every key keeps the finger's height floor");
            for (int b = a + 1; b < UI_KEYBOARD_KEY_COUNT; b++) {
                const UiRect q = kl.key[b];
                const int apart = kr.x + kr.w <= q.x + 0.01f || q.x + q.w <= kr.x + 0.01f ||
                                  kr.y + kr.h <= q.y + 0.01f || q.y + q.h <= kr.y + 0.01f;
                ASSERT(apart, "keys never overlap");
            }
        }
        // Every key is reachable from Done by arrows alone.
        UiFocusItem kb_items[UI_KEYBOARD_KEY_COUNT];
        ui_keyboard_focus_items(&f, kb_items);
        unsigned char kb_seen[UI_KEYBOARD_KEY_COUNT] = {0};
        int kb_q[UI_KEYBOARD_KEY_COUNT];
        int kb_h = 0, kb_t = 0;
        kb_seen[kb.focus] = 1;
        kb_q[kb_t++] = kb.focus;
        while (kb_h < kb_t) {
            const int cur = kb_q[kb_h++];
            static const UiDir DIRS[4] = {UI_DIR_UP, UI_DIR_DOWN, UI_DIR_LEFT, UI_DIR_RIGHT};
            for (int d = 0; d < 4; d++) {
                const int nxt = ui_focus_neighbor(kb_items, UI_KEYBOARD_KEY_COUNT, cur, DIRS[d]);
                if (!kb_seen[nxt]) {
                    kb_seen[nxt] = 1;
                    kb_q[kb_t++] = nxt;
                }
            }
        }
        ASSERT_EQ(UI_KEYBOARD_KEY_COUNT, kb_t, "every on-screen keyboard key is reachable with arrows");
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
    keyboard_type(&kb, keyboard_key_for(&kb, i18n_get(LANG_FI, STR_KEYBOARD_ERASE)), name, sizeof(name));
    ASSERT_STR_EQ("\xC3\x84ht\xC3\xA4ri-", name, "Erase removes the last letter, whole");
    RawInputState out;
    ui_keyboard_press(&kb, keyboard_key_for(&kb, i18n_get(LANG_FI, STR_KEYBOARD_DONE)), &out);
    ASSERT_EQ(1, out.confirm_pressed, "Done confirms the name like Enter");

    name[0] = '\0';
    ui_keyboard_reset(&kb, name);
    const char* initial_name[] = {"P", ".",       i18n_get(LANG_FI, STR_KEYBOARD_SPACE), "H", "e", "i", "n", "i",
                                  "l", "\xC3\xA4"};
    for (size_t i = 0; i < sizeof(initial_name) / sizeof(initial_name[0]); i++) {
        keyboard_type(&kb, keyboard_key_for(&kb, initial_name[i]), name, sizeof(name));
    }
    ASSERT_STR_EQ("P. Heinil\xC3\xA4", name, "an abbreviated first name works on the on-screen keyboard");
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

    // 6. The back button, at its one place: the corner of where the screen lays out.
    const ScreenGeometry back_screen = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    const UiFrame back_ui = ui_frame(&back_screen, UI_POINTER_FINE);
    ASSERT_EQ(
        1,
        ui_back_clicked(
            &(PointerState){.active = 1,
                            .kind = POINTER_KIND_TOUCH,
                            .x = 100.0f,
                            .y = 60.0f,
                            .start_x = 100.0f,
                            .start_y = 60.0f,
                            .clicked = 1},
            &back_ui
        ),
        "a click on the back button"
    );
    ASSERT_EQ(0, ui_back_clicked(&click, &back_ui), "a click elsewhere");
    return TEST_PASSED;
}

// A grid takes the fewest columns whose rows fit, scrolls only when its width allows no more, and the arrows walk it in
// the order it is read.
int test_ui_grid_folds_then_scrolls_and_walks_as_it_reads(void)
{
    const UiGrid tall = ui_grid_fitted((UiRect){0.0f, 0.0f, 1300.0f, 700.0f}, 12, 480.0f, 50.0f, 10.0f, 5.0f, 1);
    ASSERT_EQ(1, tall.columns, "twelve rows that fit stand in one column, however wide the room");
    const UiGrid folded = ui_grid_fitted((UiRect){0.0f, 0.0f, 1300.0f, 400.0f}, 12, 480.0f, 50.0f, 10.0f, 5.0f, 1);
    ASSERT_EQ(2, folded.columns, "a lower room folds them in two");
    const UiGrid narrow = ui_grid_fitted((UiRect){0.0f, 100.0f, 500.0f, 200.0f}, 12, 480.0f, 50.0f, 10.0f, 5.0f, 1);
    ASSERT_EQ(1, narrow.columns, "a room no wider than one column keeps one");
    ASSERT(ui_grid_content_height(&narrow) > narrow.viewport.h, "and scrolls");

    // Read down: the seventh cell heads the second column. Read across, it does not.
    const UiRect first = ui_grid_item(&folded, NULL, 0);
    const UiRect seventh = ui_grid_item(&folded, NULL, 6);
    ASSERT(seventh.y == first.y && seventh.x > first.x, "a grid read down fills a column before the next");
    UiGrid across = folded;
    across.reads_down = 0;
    ASSERT(ui_grid_item(&across, NULL, 1).y == first.y, "one read across fills its row");

    int at = 0;
    ASSERT_EQ(1, ui_grid_step(&folded, &at, UI_DIR_RIGHT), "RIGHT crosses the columns");
    ASSERT_EQ(6, at, "to the cell level with it");
    ASSERT_EQ(0, ui_grid_step(&folded, &at, UI_DIR_UP), "at the top edge the arrow is not the grid's");
    ASSERT_EQ(6, at, "and focus has not moved");
    at = 5;
    ASSERT_EQ(0, ui_grid_step(&folded, &at, UI_DIR_DOWN), "nor does the foot of a column lead to the next one's head");

    // Out of view: no pointer, no spatial focus; walking there brings it into view.
    UiScrollState scroll = {0};
    UiFocusItem items[13];
    ui_grid_focus_items(&narrow, &scroll, 0, items);
    items[12] = (UiFocusItem){{0.0f, 320.0f, 500.0f, 50.0f}, 1}; // a button beneath the grid
    ASSERT(items[0].enabled && !items[11].enabled, "only cells in view are offered");
    int focus = 0;
    for (int i = 0; i < 11; i++) {
        ui_grid_focus_items(&narrow, &scroll, focus, items);
        ui_grid_move_focus(&narrow, &scroll, items, 13, &focus, UI_DIR_DOWN);
        ASSERT_EQ(i + 1, focus, "DOWN walks through cells out of view");
        ASSERT(ui_grid_shows(&narrow, &scroll, focus), "and shows each");
    }
    ui_grid_focus_items(&narrow, &scroll, focus, items);
    ui_grid_move_focus(&narrow, &scroll, items, 13, &focus, UI_DIR_DOWN);
    ASSERT_EQ(12, focus, "past the last cell, DOWN reaches the button");
    // The wheel turns the focused cell out of view beneath: what is left of it never covers the button.
    focus = 11;
    scroll.scroll_y = 0.0f;
    ui_grid_focus_items(&narrow, &scroll, focus, items);
    ASSERT(
        items[11].rect.y + items[11].rect.h <= narrow.viewport.y + narrow.viewport.h,
        "a cell out of view covers nothing"
    );
    focus = 0;
    scroll.scroll_y = ui_scroll_max_offset(ui_grid_content_height(&narrow), narrow.viewport.h);
    ui_grid_focus_items(&narrow, &scroll, focus, items);
    ASSERT_FLOAT_EQ(
        0.0f, items[0].rect.h, 0.01f, "one turned out of view above has no height left, not less than none"
    );
    return TEST_PASSED;
}

// Back stands at the left and the way on at the right, a short frame's body takes the dock's row, and only tabs that do
// not fit the bar get rows of their own.
int test_ui_scaffold_gives_a_short_body_the_docks_row(void)
{
    const ScreenGeometry desk = screen_geometry((ScreenSurface){1920, 1080, 1.0f, {0}});
    const UiFrame tall = ui_frame(&desk, UI_POINTER_FINE);
    UiScaffoldNeeds needs = {.body_h = 700.0f, .dock_rows = 1, .most_w = 1000.0f};
    UiScaffold at = ui_scaffold(&tall, &needs);
    const UiRect back = ui_back_button_rect(&tall);
    const UiRect corner_of_all = ui_way_on_rect(&tall);
    ASSERT(!at.dock_in_bar && at.way_on.y > at.body.y + at.body.h, "with height to spare the way on stands beneath");
    ASSERT(at.way_on.x == corner_of_all.x && at.way_on.y == corner_of_all.y, "in the one corner every way on has");
    ASSERT(at.heading.x > back.x + back.w && at.heading.y == back.y && at.heading.h == back.h, "the title beside Back");
    ASSERT_FLOAT_EQ(960.0f, at.body.x + 0.5f * at.body.w, 0.01f, "a body of its own width is centred");
    ASSERT(
        at.hint.x == at.body.x && at.hint.x + at.hint.w < at.way_on.x, "help begins under the body, clear of the way on"
    );

    const ScreenGeometry hand = screen_geometry((ScreenSurface){2424, 1080, 2.625f, {0}});
    const ScreenGeometry readable = screen_readable(&hand, ui_least_unit(UI_POINTER_COARSE));
    UiFrame low = ui_frame(&readable, UI_POINTER_COARSE);
    low.corner = (UiRect){low.safe.w - 88.0f, 16.0f, 68.0f, 68.0f};
    needs = (UiScaffoldNeeds){.body_h = 450.0f, .dock_rows = 1};
    at = ui_scaffold(&low, &needs);
    ASSERT(at.dock_in_bar, "on a phone held sideways it stands in the bar");
    ASSERT_FLOAT_EQ(ui_back_button_rect(&low).y, at.way_on.y, 0.01f, "level with Back");
    ASSERT(at.way_on.x + at.way_on.w < low.corner.x, "clear of the corner button");
    ASSERT(at.heading.x + at.heading.w <= at.way_on.x, "and of the title");
    ASSERT(at.body.h >= 450.0f, "and the body has the height it asked for");

    const UiTabs wide = {.count = 6, .least_w = low.safe.w, .columns_beneath = 3, .beneath_h = 138.0f};
    needs.tabs = &wide;
    at = ui_scaffold(&low, &needs);
    ASSERT(at.tabs_beneath && at.heading.y > ui_back_button_rect(&low).y, "tabs too wide for the bar go beneath it");
    ASSERT(at.body.y >= at.heading.y + at.heading.h, "and the body beneath them");
    return TEST_PASSED;
}

// The title, the body's top and the way on stand where the frame puts them, whatever a screen holds: nothing jumps from
// screen to screen, and widening a window by a pixel moves nothing by more.
int test_ui_scaffold_keeps_still(void)
{
    float before[2] = {0.0f, 0.0f};
    for (int width = 700; width <= 1920; width++) {
        const ScreenGeometry window = screen_geometry((ScreenSurface){width, 800, 1.0f, {0}});
        const ScreenGeometry readable = screen_readable(&window, ui_least_unit(UI_POINTER_FINE));
        const UiFrame ui = ui_frame(&readable, UI_POINTER_FINE);
        const UiScaffoldNeeds bare = {.dock_rows = 1};
        const UiScaffoldNeeds full = {.dock_rows = 1, .most_w = 900.0f, .beside_w = UI_LESSER_WIDTH};
        const UiScaffold a = ui_scaffold(&ui, &bare);
        const UiScaffold b = ui_scaffold(&ui, &full);
        ASSERT(a.heading.x == b.heading.x && a.heading.y == b.heading.y, "one place for every title");
        ASSERT(a.body.y == b.body.y && a.way_on.x == b.way_on.x && a.way_on.y == b.way_on.y, "one top, one way on");
        // Where they look to be, in reference pixels from the picture's corner.
        const float px = readable.reference_per_unit;
        const float now[2] = {(a.heading.x - ui.safe.x) * px, (a.body.y - ui.safe.y) * px};
        if (width > 700) ASSERT(fabsf(now[0] - before[0]) < 1.0f && fabsf(now[1] - before[1]) < 1.0f, "no jump");
        before[0] = now[0];
        before[1] = now[1];
    }
    return TEST_PASSED;
}

int test_ui_choice_row_and_scroll_focus(void)
{
    // Wide: label left, three choices beside it in one row.
    const UiChoiceRow wide = ui_choice_row(100.0f, 50.0f, 900.0f, 260.0f, 40.0f, 3, 180.0f, 64.0f, 10.0f);
    ASSERT_EQ(0, wide.stacked, "wide choice row keeps choices beside the label");
    ASSERT_EQ(3, wide.columns, "all three choices in one row");
    ASSERT(wide.choice[0].x >= wide.label.x + wide.label.w, "choices clear the label");
    ASSERT(wide.choice[0].y == wide.choice[2].y, "all three share one baseline");

    // Narrow: label on top, choices fold across rows when too wide for one.
    const UiChoiceRow stacked = ui_choice_row(0.0f, 0.0f, 440.0f, 220.0f, 36.0f, 3, 170.0f, 64.0f, 10.0f);
    ASSERT_EQ(1, stacked.stacked, "narrow choice row stacks beneath the label");
    ASSERT_EQ(2, stacked.columns, "three 170u choices fold to two columns in 440u");
    ASSERT(stacked.choice[0].y > stacked.label.y + stacked.label.h, "choices stand beneath the label");
    ASSERT(stacked.choice[2].y > stacked.choice[0].y, "third choice wraps to the second row");

    // Two long choices in a narrow phone stack into one column so neither truncates.
    const UiChoiceRow long_two = ui_choice_row(0.0f, 0.0f, 440.0f, 220.0f, 36.0f, 2, 260.0f, 64.0f, 10.0f);
    ASSERT_EQ(1, long_two.stacked, "long pair stacks beneath label");
    ASSERT_EQ(1, long_two.columns, "and folds to one column");
    ASSERT(long_two.choice[1].y > long_two.choice[0].y, "second choice beneath first");

    // Scrolling pane focus: arrows reach off-screen pane items and scroll them into view, then leave at the edge.
    const UiRect vp = {0.0f, 100.0f, 400.0f, 140.0f};
    const float content_h = 300.0f;
    UiScrollState scroll = {0};
    UiFocusItem all[4] = {
        {{0.0f, 100.0f, 400.0f, 60.0f}, 1}, // pane 0 (in view)
        {{0.0f, 170.0f, 400.0f, 60.0f}, 1}, // pane 1 (in view)
        {{0.0f, 240.0f, 400.0f, 60.0f}, 1}, // pane 2 (below view!)
        {{0.0f, 260.0f, 400.0f, 60.0f}, 1}, // outside dock button
    };
    UiFocusItem vis[4] = {
        ui_scroll_focus_item(vp, all[0].rect, 1, 0),
        ui_scroll_focus_item(vp, all[1].rect, 1, 1),
        ui_scroll_focus_item(vp, all[2].rect, 1, 0),
        all[3],
    };
    ASSERT_EQ(0, vis[2].enabled, "off-screen pane item is disabled for pointer / outside focus");
    int focus = 1;
    ui_scroll_pane_move_focus(&scroll, vp, content_h, all, vis, 4, 0, 3, &focus, UI_DIR_DOWN);
    ASSERT_EQ(2, focus, "DOWN from last visible pane item reaches off-screen pane item");
    ASSERT(scroll.scroll_y >= 60.0f, "and scrolls it into view");
    // Update rects after scrolling and press DOWN again: leaves pane to dock button (item 3).
    for (int i = 0; i < 3; i++)
        all[i].rect.y -= scroll.scroll_y;
    for (int i = 0; i < 3; i++)
        vis[i] = ui_scroll_focus_item(vp, all[i].rect, 1, i == focus);
    ui_scroll_pane_move_focus(&scroll, vp, content_h, all, vis, 4, 0, 3, &focus, UI_DIR_DOWN);
    ASSERT_EQ(3, focus, "DOWN past the last pane item leaves to the dock");

    // Landing back on the topmost interactive row reveals any section header above it, and landing on the
    // bottommost row reveals any footer note beneath it (while keeping the focused item completely in view).
    {
        const UiRect hvp = {0.0f, 100.0f, 400.0f, 160.0f};
        const float hcontent = 320.0f; // 40u top header + two 60u rows + 120u gap/footer
        UiScrollState hscroll = {.scroll_y = 120.0f};
        UiFocusItem hall[2] = {
            {{0.0f, 100.0f + 40.0f - hscroll.scroll_y, 400.0f, 60.0f}, 1}, // row 0 under 40u header
            {{0.0f, 100.0f + 220.0f - hscroll.scroll_y, 400.0f, 60.0f}, 1}, // row 1 above 40u footer
        };
        UiFocusItem hvis[2] = {
            ui_scroll_focus_item(hvp, hall[0].rect, 1, 0),
            ui_scroll_focus_item(hvp, hall[1].rect, 1, 1),
        };
        int hfocus = 1;
        ui_scroll_pane_move_focus(&hscroll, hvp, hcontent, hall, hvis, 2, 0, 2, &hfocus, UI_DIR_UP);
        ASSERT_EQ(0, hfocus, "UP moves to the topmost interactive row");
        ASSERT_NEAR(0.0f, hscroll.scroll_y, 0.1f, "topmost row snaps scroll to 0 to reveal section header above it");
        hall[0].rect.y = 100.0f + 40.0f - hscroll.scroll_y;
        hall[1].rect.y = 100.0f + 220.0f - hscroll.scroll_y;
        hvis[0] = ui_scroll_focus_item(hvp, hall[0].rect, 1, 1);
        hvis[1] = ui_scroll_focus_item(hvp, hall[1].rect, 1, 0);
        ui_scroll_pane_move_focus(&hscroll, hvp, hcontent, hall, hvis, 2, 0, 2, &hfocus, UI_DIR_DOWN);
        ASSERT_EQ(1, hfocus, "DOWN moves to the bottommost interactive row");
        ASSERT_NEAR(160.0f, hscroll.scroll_y, 0.1f, "bottommost row snaps scroll to end to reveal footer below it");
    }
    return TEST_PASSED;
}

int test_ui_table_columns(void)
{
    const UiTableColSpec cols[6] = {
        {40.0f, 0.0f, 0}, // # (stays)
        {180.0f, 1.0f, 0}, // Club (stays, absorbs surplus)
        {50.0f, 0.0f, 2}, // W (rank 2, drops with L)
        {50.0f, 0.0f, 2}, // L (rank 2)
        {80.0f, 0.0f, 1}, // R (rank 1)
        {60.0f, 0.0f, 0}, // PTS (stays)
    };
    // Wide: all 6 shown, surplus goes to Club.
    const UiTableColumns wide = ui_table_columns(10.0f, 800.0f, cols, 6, 8.0f);
    ASSERT_EQ(6, wide.shown_count, "wide table keeps all six columns");
    ASSERT(wide.w[1] > 400.0f, "weighted column absorbs surplus width");
    ASSERT_NEAR(810.0f, wide.x[5] + wide.w[5], 0.1f, "last column ends at x + w");

    // Medium (420u): rank 2 pair (W, L) drops together, keeping #, Club, R, PTS (40+180+80+60+24 = 384 <= 420).
    const UiTableColumns med = ui_table_columns(0.0f, 420.0f, cols, 6, 8.0f);
    ASSERT_EQ(4, med.shown_count, "medium table drops rank 2 columns together");
    ASSERT_EQ(0, med.shown[2], "W stepped aside");
    ASSERT_EQ(0, med.shown[3], "L stepped aside with W");
    ASSERT_EQ(1, med.shown[4], "R stays");

    // Narrow (320u): rank 1 (R) also drops, leaving only rank 0 (#, Club, PTS = 280+16 = 296 <= 320).
    const UiTableColumns nar = ui_table_columns(0.0f, 320.0f, cols, 6, 8.0f);
    ASSERT_EQ(3, nar.shown_count, "narrow table drops rank 1 too");
    ASSERT_EQ(0, nar.shown[4], "R stepped aside");
    ASSERT(nar.shown[0] && nar.shown[1] && nar.shown[5], "rank 0 columns always stay");
    ASSERT_NEAR(320.0f, nar.x[5] + nar.w[5], 0.1f, "kept columns fill width");
    return TEST_PASSED;
}
