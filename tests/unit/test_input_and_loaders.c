#include "test_helpers.h"
#include "all_unit.h"
#include "gamepad.h"
#include "i18n.h"
#include "input.h"
#include "input_profile.h"
#include "key_config.h"
#include "loadobj.h"
#include "platform.h"

#include <stdio.h>
#include <string.h>

int test_input_rapid_release_repress_clears_released(void)
{
    KeyStates keys;
    unsigned char phys_down[PHYS_KEY_COUNT] = {0};

    key_config_load_active(NULL);
    ASSERT_EQ(0, init_input(&keys), "init_input succeeds");

    // Tick 1: press Pad 0 action (default Enter)
    phys_down[PHYS_KEY_ENTER] = 1;
    update_input(&keys, phys_down);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 on press");
    ASSERT_EQ(1, keys.pressed[0][KEY_2], "pressed=1 on press");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 on press");

    // Tick 2: hold
    update_input(&keys, phys_down);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 while held");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "pressed=0 while held");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 while held");

    // Tick 3: release
    phys_down[PHYS_KEY_ENTER] = 0;
    update_input(&keys, phys_down);
    ASSERT_EQ(0, keys.down[0][KEY_2], "down=0 on release");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "pressed=0 on release");
    ASSERT_EQ(1, keys.released[0][KEY_2], "released=1 on release");

    // Tick 4: immediate re-press on the very next tick (double-tap) MUST clear released!
    phys_down[PHYS_KEY_ENTER] = 1;
    update_input(&keys, phys_down);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 on immediate re-press");
    ASSERT_EQ(1, keys.pressed[0][KEY_2], "pressed=1 on immediate re-press");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 on immediate re-press");

    // Tick 5: continued hold keeps released=0
    update_input(&keys, phys_down);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 on hold after re-press");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "pressed=0 on hold after re-press");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 on hold after re-press");

    // Tick 6: release, then clear_released_keys drops edge without clearing down
    phys_down[PHYS_KEY_ENTER] = 0;
    update_input(&keys, phys_down);
    ASSERT_EQ(1, keys.released[0][KEY_2], "released=1 on second release");
    clear_released_keys(&keys);
    ASSERT_EQ(0, keys.released[0][KEY_2], "clear_released_keys clears released");

    // Tick 7: staying released keeps released=0
    update_input(&keys, phys_down);
    ASSERT_EQ(0, keys.released[0][KEY_2], "released stays 0 on idle tick");

    // Focus-loss reset clears held state cleanly
    phys_down[PHYS_KEY_ENTER] = 1;
    update_input(&keys, phys_down);
    reset_input_state(&keys);
    ASSERT_EQ(0, keys.down[0][KEY_2], "reset_input_state clears down");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "reset_input_state clears pressed");
    ASSERT_EQ(0, keys.released[0][KEY_2], "reset_input_state clears released");

    return TEST_PASSED;
}

int test_platform_save_path_bounds(void)
{
    char buf[PATH_MAX];
    ASSERT_EQ(1, platform_get_save_path(NULL, sizeof(buf), 0), "NULL buffer rejected");
    ASSERT_EQ(1, platform_get_save_path(buf, 0, 0), "zero-length buffer rejected");
    ASSERT_EQ(1, platform_get_save_path(buf, 4, 0), "undersized buffer rejected cleanly");

    ASSERT_EQ(0, platform_get_save_path(buf, sizeof(buf), 2), "normal buffer succeeds");
    ASSERT(strstr(buf, "cup_2.xml") != NULL, "save path names slot file");

    ASSERT_EQ(1, platform_get_debug_log_path(NULL, sizeof(buf)), "NULL debug log buffer rejected");
    ASSERT_EQ(1, platform_get_debug_log_path(buf, 0), "zero-length debug log buffer rejected");
    ASSERT_EQ(1, platform_get_debug_log_path(buf, 4), "undersized debug log buffer rejected");
    ASSERT_EQ(0, platform_get_debug_log_path(buf, sizeof(buf)), "debug log path succeeds");
    ASSERT(strstr(buf, "debug.log") != NULL, "debug log path names debug.log in user dir");
    return TEST_PASSED;
}

int test_load_obj_formats_and_error_paths(void)
{
    MeshObject mesh;
    ASSERT_EQ(OBJ_FILE_OPEN_FAILED, load_obj(NULL, NULL, &mesh), "NULL path rejected");
    ASSERT_EQ(OBJ_FILE_OPEN_FAILED, load_obj("data/models/does_not_exist.obj", NULL, &mesh), "missing OBJ rejected");

    // Real shipped asset loads cleanly
    ASSERT_EQ(OBJ_NO_ERROR, load_obj("data/models/plane.obj", NULL, &mesh), "shipped plane.obj loads");
    ASSERT(mesh.face_count > 0 && mesh.position_count > 0, "plane.obj has faces and vertices");
    clean_mesh(&mesh);

    // Minimal v-only and v//vn and v/vt formats all parse cleanly
    const char* path = "/tmp/pnb_test_mesh_formats.obj";
    FILE* fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp OBJ opened");
    fputs(
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "vt 0 0\n"
        "vt 1 0\n"
        "vt 0 1\n"
        "vn 0 0 1\n"
        "f 1/1/1 2/2/1 3/3/1\n"
        "f 1//1 2//1 3//1\n"
        "f 1/1 2/2 3/3\n"
        "f 1 2 3\n",
        fp
    );
    fclose(fp);

    ASSERT_EQ(OBJ_NO_ERROR, load_obj(path, NULL, &mesh), "all 4 triangle OBJ face formats load");
    ASSERT_EQ(4u, mesh.face_count, "all 4 faces parsed");
    ASSERT_EQ(0, mesh.face_list[0], "face 0 v0 index is 0-based");
    ASSERT_EQ(0, mesh.face_list[12 + 3], "v//vn defaults texcoord to 0");
    ASSERT_EQ(0, mesh.face_list[24 + 1], "v/vt defaults normal to 0");
    ASSERT_EQ(2, mesh.face_list[36 + 8], "v-only v2 index is 0-based");
    clean_mesh(&mesh);

    // Malformed face fails cleanly without leaking
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp, "temp malformed OBJ opened");
    fputs("v 0 0 0\nv 1 0 0\nv 0 1 0\nf bad line\n", fp);
    fclose(fp);
    ASSERT_EQ(OBJ_FACE_TYPE_UNSUPPORTED, load_obj(path, NULL, &mesh), "malformed face rejected cleanly");
    ASSERT(mesh.face_list == NULL, "failed load_obj leaves face_list NULL");

    remove(path);
    return TEST_PASSED;
}

int test_input_logical_composes_keyboard_and_virtual_sources(void)
{
    KeyStates keys;
    KeyBindings bindings;
    key_config_set_defaults(&bindings);
    ASSERT_EQ(0, init_input(&keys), "init_input succeeds");

    // Tick 1: virtual pad 0 presses ACTION + UP while physical keyboard is idle
    unsigned char phys_down[PHYS_KEY_COUNT] = {0};
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT] = {{0}};
    input_sample_keyboard(phys_down, &bindings, logical_down);
    logical_down[0][KEY_2] = 1;
    logical_down[0][KEY_UP] = 1;
    update_input_logical(&keys, logical_down);

    ASSERT_EQ(1, keys.down[0][KEY_2], "virtual ACTION down=1");
    ASSERT_EQ(1, keys.pressed[0][KEY_2], "virtual ACTION pressed=1");
    ASSERT_EQ(1, keys.down[0][KEY_UP], "virtual UP down=1");
    ASSERT_EQ(0, keys.down[1][KEY_2], "pad 1 unaffected");

    // Tick 2: physical Enter joins while virtual releases -> ACTION stays held with no false edge
    phys_down[PHYS_KEY_ENTER] = 1;
    memset(logical_down, 0, sizeof(logical_down));
    input_sample_keyboard(phys_down, &bindings, logical_down);
    update_input_logical(&keys, logical_down);

    ASSERT_EQ(1, keys.down[0][KEY_2], "physical keyboard sustains ACTION");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "sustained ACTION has pressed=0");
    ASSERT_EQ(0, keys.released[0][KEY_2], "sustained ACTION has released=0");
    ASSERT_EQ(1, keys.released[0][KEY_UP], "released virtual UP emits release edge");

    // Tick 3: release physical Enter -> clean release edge
    phys_down[PHYS_KEY_ENTER] = 0;
    memset(logical_down, 0, sizeof(logical_down));
    input_sample_keyboard(phys_down, &bindings, logical_down);
    update_input_logical(&keys, logical_down);
    ASSERT_EQ(0, keys.down[0][KEY_2], "ACTION released");
    ASSERT_EQ(1, keys.released[0][KEY_2], "ACTION emits release edge");

    return TEST_PASSED;
}

int test_input_profile_pads_and_localized_labels(void)
{
    KeyBindings bindings;
    key_config_set_defaults(&bindings);

    InputProfile profile;
    input_profile_set_defaults(&profile);
    ASSERT_EQ(HUMAN_PAD_COUNT, profile.available_human_pads, "defaults expose all human pads");
    ASSERT_EQ(1, input_profile_pad_available(&profile, 0), "pad 0 available by default");
    ASSERT_EQ(1, input_profile_pad_available(&profile, 1), "pad 1 available by default");
    ASSERT_EQ(0, input_profile_pad_available(&profile, 2), "out-of-range pad unavailable");

    // Configure single-pad touch and verify bounds clamping
    input_profile_configure(&profile, 0, INPUT_DEVICE_TOUCH);
    ASSERT_EQ(1, profile.available_human_pads, "0 pads clamps to 1");
    ASSERT_EQ(1, input_profile_pad_available(&profile, 0), "pad 0 available on 1-pad touch");
    ASSERT_EQ(0, input_profile_pad_available(&profile, 1), "pad 1 unavailable on 1-pad touch");

    input_profile_configure(&profile, 99, INPUT_DEVICE_KEYBOARD);
    ASSERT_EQ(HUMAN_PAD_COUNT, profile.available_human_pads, "excess pads clamp to HUMAN_PAD_COUNT");

    // Touch labels (FI & EN)
    input_profile_configure(&profile, 1, INPUT_DEVICE_TOUCH);
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_ACTION, LANG_FI), "A") == 0,
        "touch action label is A"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_SECOND_ACTION, LANG_EN), "B") == 0,
        "touch second action label is B"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_STRAFE_LEFT, LANG_FI), "<") == 0,
        "touch strafe left label is <"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_STRAFE_RIGHT, LANG_EN), ">") == 0,
        "touch strafe right label is >"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_PAUSE, LANG_FI), "Tauko") == 0,
        "touch pause label FI"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_PAUSE, LANG_EN), "Pause") == 0,
        "touch pause label EN"
    );

    char dir_buf[64];
    input_profile_format_directions(&profile, &bindings, 0, LANG_FI, 1, dir_buf, sizeof(dir_buf));
    ASSERT(strcmp(dir_buf, "Ohjain") == 0, "compact touch directions FI");
    input_profile_format_directions(&profile, &bindings, 0, LANG_FI, 0, dir_buf, sizeof(dir_buf));
    ASSERT(strcmp(dir_buf, "Ristiohjain") == 0, "full touch directions FI");
    input_profile_format_directions(&profile, &bindings, 0, LANG_EN, 0, dir_buf, sizeof(dir_buf));
    ASSERT(strcmp(dir_buf, "D-pad") == 0, "touch directions EN");

    // Keyboard labels delegate to KeyBindings
    input_profile_set_defaults(&profile);
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_ACTION, LANG_FI), "Enter") == 0,
        "keyboard pad 0 action is Enter"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 1, INPUT_CONTROL_ACTION, LANG_EN), "Space") == 0,
        "keyboard pad 1 action is Space"
    );
    input_profile_format_directions(&profile, &bindings, 0, LANG_EN, 1, dir_buf, sizeof(dir_buf));
    ASSERT(strcmp(dir_buf, "Arrows") == 0, "keyboard compact directions EN");

    // Gamepad labels (FI & EN) and per-pad independent device switching
    input_profile_set_defaults(&profile);
    input_profile_set_pad_device(&profile, 0, INPUT_DEVICE_GAMEPAD);
    ASSERT_EQ(INPUT_DEVICE_GAMEPAD, (int)profile.pad_device[0], "pad 0 switched to gamepad");
    ASSERT_EQ(INPUT_DEVICE_KEYBOARD, (int)profile.pad_device[1], "pad 1 stays keyboard");
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_ACTION, LANG_FI), "A") == 0,
        "gamepad action label is A"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_STRAFE_LEFT, LANG_EN), "LB") == 0,
        "gamepad strafe left is LB"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_STRAFE_RIGHT, LANG_FI), "RB") == 0,
        "gamepad strafe right is RB"
    );
    ASSERT(
        strcmp(input_profile_control_label(&profile, &bindings, 0, INPUT_CONTROL_PAUSE, LANG_FI), "Start") == 0,
        "gamepad pause is Start"
    );
    input_profile_format_directions(&profile, &bindings, 0, LANG_FI, 1, dir_buf, sizeof(dir_buf));
    ASSERT(strcmp(dir_buf, "Ohjain / Sauva") == 0, "compact gamepad directions FI");
    input_profile_format_directions(&profile, &bindings, 0, LANG_EN, 0, dir_buf, sizeof(dir_buf));
    ASSERT(strcmp(dir_buf, "D-pad / Left Stick") == 0, "full gamepad directions EN");

    // Active global roundtrip + restore defaults
    InputProfile saved = *input_profile_get_active();
    input_profile_configure(&profile, 1, INPUT_DEVICE_TOUCH);
    input_profile_set_active(&profile);
    ASSERT_EQ(1, input_profile_get_active()->available_human_pads, "active profile stores 1 pad");
    ASSERT_EQ(INPUT_DEVICE_TOUCH, (int)input_profile_get_active()->pad_device[0], "active profile stores touch");
    input_profile_set_active(&saved);
    ASSERT_EQ(HUMAN_PAD_COUNT, input_profile_get_active()->available_human_pads, "active profile restored");

    return TEST_PASSED;
}

int test_gamepad_deadzone_snapping_and_multi_pad_compaction(void)
{
    GamepadSnapshot slots[GAMEPAD_MAX_SLOTS];
    unsigned char logical_down[HUMAN_PAD_COUNT][KEY_COUNT];
    int active[HUMAN_PAD_COUNT];
    const int both_8way[HUMAN_PAD_COUNT] = {0, 0};
    const int both_4way[HUMAN_PAD_COUNT] = {1, 1};
    const int mixed_2p[HUMAN_PAD_COUNT] = {1, 0};

    // 1. Sub-deadzone stick drift must not trigger directions or mark pad active
    memset(slots, 0, sizeof(slots));
    memset(logical_down, 0, sizeof(logical_down));
    slots[0].connected = 1;
    slots[0].left_x = 0.20f;
    slots[0].left_y = -0.20f;
    slots[0].right_x = 0.30f;
    int connected = gamepad_sample_pads(slots, GAMEPAD_MAX_SLOTS, both_8way, logical_down, active);
    ASSERT_EQ(1, connected, "1 connected gamepad reported");
    ASSERT_EQ(0, active[0], "stick drift inside deadzone is inactive");
    ASSERT_EQ(0, logical_down[0][KEY_RIGHT], "drift emits no RIGHT");
    ASSERT_EQ(0, logical_down[0][KEY_UP], "drift emits no UP");
    ASSERT_EQ(0, logical_down[0][KEY_PLUS], "right-stick drift emits no STRAFE_RIGHT");

    // 2. 8-way diagonal fielding works when cardinal_only=0 and action is not held
    memset(logical_down, 0, sizeof(logical_down));
    slots[0].left_x = 0.80f;
    slots[0].left_y = -0.75f;
    gamepad_sample_pads(slots, GAMEPAD_MAX_SLOTS, both_8way, logical_down, active);
    ASSERT_EQ(1, active[0], "diagonal stick marks pad 0 active");
    ASSERT_EQ(1, logical_down[0][KEY_RIGHT], "8-way diagonal sets RIGHT");
    ASSERT_EQ(1, logical_down[0][KEY_UP], "8-way diagonal sets UP");

    // 3. Holding primary action (throw!) snaps the exact same diagonal stick to strict 4-way
    memset(logical_down, 0, sizeof(logical_down));
    slots[0].buttons = GAMEPAD_BTN_SOUTH;
    gamepad_sample_pads(slots, GAMEPAD_MAX_SLOTS, both_8way, logical_down, active);
    ASSERT_EQ(1, logical_down[0][KEY_2], "SOUTH button sets KEY_2");
    ASSERT_EQ(1, logical_down[0][KEY_RIGHT], "dominant X axis kept on throw snap");
    ASSERT_EQ(0, logical_down[0][KEY_UP], "secondary Y axis suppressed on throw snap");

    // 4. cardinal_only=1 (menus/batting) also snaps diagonal stick to 4-way without holding action
    memset(logical_down, 0, sizeof(logical_down));
    slots[0].buttons = 0u;
    slots[0].left_x = 0.50f;
    slots[0].left_y = 0.85f;
    gamepad_sample_pads(slots, GAMEPAD_MAX_SLOTS, both_4way, logical_down, active);
    ASSERT_EQ(0, logical_down[0][KEY_RIGHT], "cardinal_only suppresses weaker X axis");
    ASSERT_EQ(1, logical_down[0][KEY_DOWN], "cardinal_only keeps dominant DOWN axis");

    // 5. Mixed 2P snapping: pad 0 (batting) snaps 4-way while pad 1 (fielding) moves 8-way diagonally
    memset(slots, 0, sizeof(slots));
    memset(logical_down, 0, sizeof(logical_down));
    slots[0].connected = 1;
    slots[0].left_x = 0.80f;
    slots[0].left_y = -0.75f;
    slots[1].connected = 1;
    slots[1].left_x = 0.80f;
    slots[1].left_y = -0.75f;
    gamepad_sample_pads(slots, GAMEPAD_MAX_SLOTS, mixed_2p, logical_down, active);
    ASSERT_EQ(1, logical_down[0][KEY_RIGHT], "batting pad 0 keeps dominant axis");
    ASSERT_EQ(0, logical_down[0][KEY_UP], "batting pad 0 suppresses secondary axis");
    ASSERT_EQ(1, logical_down[1][KEY_RIGHT], "fielding pad 1 keeps X diagonal");
    ASSERT_EQ(1, logical_down[1][KEY_UP], "fielding pad 1 keeps Y diagonal");

    // 6. Disconnected gap compaction + buttons/LB/RB/Start across two pads
    memset(slots, 0, sizeof(slots));
    memset(logical_down, 0, sizeof(logical_down));
    slots[1].connected = 1;
    slots[1].buttons = GAMEPAD_BTN_LB | GAMEPAD_BTN_START | GAMEPAD_BTN_EAST;
    slots[3].connected = 1;
    slots[3].right_x = 0.80f;
    slots[3].buttons = GAMEPAD_BTN_DPAD_LEFT;
    connected = gamepad_sample_pads(slots, GAMEPAD_MAX_SLOTS, both_4way, logical_down, active);
    ASSERT_EQ(2, connected, "2 connected gamepads counted across sparse slots");
    ASSERT_EQ(1, active[0], "sparse slot 1 compacted to pad 0");
    ASSERT_EQ(1, active[1], "sparse slot 3 compacted to pad 1");
    ASSERT_EQ(1, logical_down[0][KEY_MINUS], "LB maps to KEY_MINUS");
    ASSERT_EQ(1, logical_down[0][KEY_HOME], "START maps to KEY_HOME");
    ASSERT_EQ(1, logical_down[0][KEY_1], "EAST maps to KEY_1");
    ASSERT_EQ(1, logical_down[1][KEY_PLUS], "right stick +X maps to KEY_PLUS on pad 1");
    ASSERT_EQ(1, logical_down[1][KEY_LEFT], "D-pad left maps to KEY_LEFT on pad 1");

    return TEST_PASSED;
}
