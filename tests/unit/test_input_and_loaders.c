#include "test_helpers.h"
#include "all_unit.h"
#include "gamepad.h"
#include "i18n.h"
#include "input.h"
#include "input_profile.h"
#include "input_router.h"
#include "kit_atlas.h"
#include "key_config.h"
#include "loadobj.h"
#include "platform.h"
#include "log.h"
#include "profile_migrate.h"
#include "raw_input.h"
#include "season.h"
#include "settings.h"
#include "hall_of_fame.h"
#include "fill_player_data.h"
#include <sys/stat.h>
#include <unistd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int test_input_rapid_release_repress_clears_released(void)
{
    KeyStates keys;
    KeyBindings bindings;
    unsigned char phys_down[PHYS_KEY_COUNT] = {0};

    key_config_set_defaults(&bindings);
    ASSERT_EQ(0, init_input(&keys), "init_input succeeds");

    // Tick 1: press Pad 0 action (default Enter)
    phys_down[PHYS_KEY_ENTER] = 1;
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 on press");
    ASSERT_EQ(1, keys.pressed[0][KEY_2], "pressed=1 on press");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 on press");

    // Tick 2: hold
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 while held");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "pressed=0 while held");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 while held");

    // Tick 3: release
    phys_down[PHYS_KEY_ENTER] = 0;
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(0, keys.down[0][KEY_2], "down=0 on release");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "pressed=0 on release");
    ASSERT_EQ(1, keys.released[0][KEY_2], "released=1 on release");

    // Tick 4: immediate re-press on the very next tick (double-tap) MUST clear released!
    phys_down[PHYS_KEY_ENTER] = 1;
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 on immediate re-press");
    ASSERT_EQ(1, keys.pressed[0][KEY_2], "pressed=1 on immediate re-press");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 on immediate re-press");

    // Tick 5: continued hold keeps released=0
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(1, keys.down[0][KEY_2], "down=1 on hold after re-press");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "pressed=0 on hold after re-press");
    ASSERT_EQ(0, keys.released[0][KEY_2], "released=0 on hold after re-press");

    // Tick 6: release, then clear_released_keys drops edge without clearing down
    phys_down[PHYS_KEY_ENTER] = 0;
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(1, keys.released[0][KEY_2], "released=1 on second release");
    clear_released_keys(&keys);
    ASSERT_EQ(0, keys.released[0][KEY_2], "clear_released_keys clears released");

    // Tick 7: staying released keeps released=0
    update_input(&keys, phys_down, &bindings);
    ASSERT_EQ(0, keys.released[0][KEY_2], "released stays 0 on idle tick");

    // Focus-loss reset clears held state cleanly
    phys_down[PHYS_KEY_ENTER] = 1;
    update_input(&keys, phys_down, &bindings);
    reset_input_state(&keys);
    ASSERT_EQ(0, keys.down[0][KEY_2], "reset_input_state clears down");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "reset_input_state clears pressed");
    ASSERT_EQ(0, keys.released[0][KEY_2], "reset_input_state clears released");

    return TEST_PASSED;
}

// A stored path as a person reads it: beneath the home folder it begins with "~", a neighbouring folder whose name only
// starts the same is left whole, and so is a path elsewhere.
int test_platform_path_for_people_shortens_home(void)
{
    const char* prev = getenv("HOME");
    char saved[512] = "";
    if (prev) snprintf(saved, sizeof(saved), "%s", prev);
    setenv("HOME", "/home/pelaaja", 1);
    char out[256];
    ASSERT_EQ(
        1, platform_path_for_people("/home/pelaaja/.pnb/export/kupla.xml", out, sizeof(out)), "a folder natively"
    );
    ASSERT_STR_EQ("~/.pnb/export/kupla.xml", out, "beneath home, it begins with ~");
    platform_path_for_people("/home/pelaaja2/.pnb", out, sizeof(out));
    ASSERT_STR_EQ("/home/pelaaja2/.pnb", out, "a folder that only starts like home stays whole");
    platform_path_for_people("/srv/pnb/export", out, sizeof(out));
    ASSERT_STR_EQ("/srv/pnb/export", out, "a path elsewhere stays whole");
    char tiny[6];
    platform_path_for_people("/home/pelaaja/.pnb/export", tiny, sizeof(tiny));
    ASSERT_STR_EQ("~/.pn", tiny, "and never runs past its buffer");
    if (prev) {
        setenv("HOME", saved, 1);
    } else {
        unsetenv("HOME");
    }
    return TEST_PASSED;
}

int test_platform_save_path_bounds(void)
{
    char buf[PATH_MAX];
    ASSERT_EQ(1, platform_get_root_dir(NULL, sizeof(buf)), "NULL root dir rejected");
    ASSERT_EQ(1, platform_get_root_dir(buf, 0), "zero-length root dir rejected");
    ASSERT_EQ(1, platform_get_root_dir(buf, 4), "undersized root dir rejected");
    ASSERT_EQ(0, platform_get_root_dir(buf, sizeof(buf)), "root dir succeeds");

    ASSERT_EQ(1, platform_get_profile_seasons_dir(NULL, sizeof(buf)), "NULL seasons dir rejected");
    ASSERT_EQ(1, platform_get_profile_seasons_dir(buf, 4), "undersized seasons dir rejected");
    ASSERT_EQ(0, platform_get_profile_seasons_dir(buf, sizeof(buf)), "seasons dir succeeds");
    ASSERT(strstr(buf, "profile/seasons") != NULL, "seasons dir lives under profile/seasons");

    ASSERT_EQ(0, platform_get_profile_clubs_dir(buf, sizeof(buf)), "clubs dir succeeds");
    ASSERT(strstr(buf, "profile/clubs") != NULL, "clubs dir lives under profile/clubs");

    ASSERT_EQ(0, platform_get_profile_champions_dir(buf, sizeof(buf)), "champions dir succeeds");
    ASSERT(strstr(buf, "profile/champions") != NULL, "champions dir lives under profile/champions");

    ASSERT_EQ(1, platform_get_controls_path(NULL, sizeof(buf)), "NULL controls path buffer rejected");
    ASSERT_EQ(0, platform_get_controls_path(buf, sizeof(buf)), "controls path succeeds");
    ASSERT(strstr(buf, "device/controls.cfg") != NULL, "controls path lives under device/controls.cfg");

    ASSERT_EQ(0, platform_get_settings_path(buf, sizeof(buf)), "settings path succeeds");
    ASSERT(strstr(buf, "device/settings.cfg") != NULL, "settings path lives under device/settings.cfg");

    ASSERT_EQ(1, platform_get_invariant_dump_path(NULL, sizeof(buf)), "NULL invariant dump buffer rejected");
    ASSERT_EQ(1, platform_get_invariant_dump_path(buf, 0), "zero-length invariant dump buffer rejected");
    ASSERT_EQ(1, platform_get_invariant_dump_path(buf, 4), "undersized invariant dump buffer rejected");
    ASSERT_EQ(0, platform_get_invariant_dump_path(buf, sizeof(buf)), "invariant dump path succeeds");
    ASSERT(
        strstr(buf, "device/diagnostics/invariant.json") != NULL,
        "invariant path lives under device/diagnostics/invariant.json"
    );

    ASSERT_EQ(0, platform_get_diagnostics_log_path(buf, sizeof(buf)), "diagnostics log path succeeds");
    ASSERT(strstr(buf, "device/diagnostics/log.txt") != NULL, "log path lives under device/diagnostics/log.txt");

    ASSERT_EQ(0, platform_get_export_dir(buf, sizeof(buf)), "export dir succeeds");
    ASSERT(strstr(buf, "export") != NULL, "export dir names export");
    return TEST_PASSED;
}

static void remove_tree_file(const char* path)
{
    remove(path);
}

static int test_write_legacy_teams_xml(const TeamData* teams, int num_teams, const char* filename)
{
    FILE* fp = fopen(filename, "w");
    if (!fp) return -1;
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<teams>\n");
    for (int i = 0; i < num_teams; i++) {
        if (team_data_write_xml(fp, &teams[i], 2) != 0) {
            fclose(fp);
            return -1;
        }
    }
    fprintf(fp, "</teams>\n");
    return (fclose(fp) == 0) ? 0 : -1;
}

int test_settings_and_profile_migration_idempotent(void)
{
    // 1. DeviceSettings load/save roundtrip and future-version refusal
    const char* cfg_path = "/tmp/pnb_test_device_settings.cfg";
    remove(cfg_path);
    DeviceSettings loaded = {.has_language = 1, .language = LANG_EN};
    ASSERT_EQ(0, settings_load_file(cfg_path, &loaded), "missing settings file succeeds with defaults");
    ASSERT_EQ(0, loaded.has_language, "missing file leaves has_language = 0");

    DeviceSettings to_save = {.has_language = 1, .language = LANG_EN};
    ASSERT_EQ(0, settings_save_file(cfg_path, &to_save), "settings_save_file succeeds");
    memset(&loaded, 0, sizeof(loaded));
    ASSERT_EQ(0, settings_load_file(cfg_path, &loaded), "settings_load_file reads saved file");
    ASSERT_EQ(1, loaded.has_language, "language flag roundtrips");
    ASSERT_EQ(LANG_EN, loaded.language, "English language roundtrips");

    FILE* fp = fopen(cfg_path, "wb");
    ASSERT_NOT_NULL(fp, "open future-version settings");
    fputs("version = 99\nlanguage = fi\n", fp);
    fclose(fp);
    ASSERT_EQ(-1, settings_load_file(cfg_path, &loaded), "future settings version rejected cleanly");
    ASSERT_EQ(LANG_EN, loaded.language, "rejected file does not clobber out");
    remove(cfg_path);

    // 2. One-time idempotent migration from legacy native layout
    const char* root = "/tmp/pnb_test_migrate_root";
    // Clean any leftovers from previous runs
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "%s/profile/.migrated", root);
    remove_tree_file(cmd);
    snprintf(cmd, sizeof(cmd), "%s/device/controls.cfg", root);
    remove_tree_file(cmd);
    snprintf(cmd, sizeof(cmd), "%s/profile/champions/77.xml", root);
    remove_tree_file(cmd);
    snprintf(cmd, sizeof(cmd), "%s/profile/seasons/42.xml", root);
    remove_tree_file(cmd);
    snprintf(cmd, sizeof(cmd), "%s/profile/clubs/t1.xml", root);
    remove_tree_file(cmd);
    snprintf(cmd, sizeof(cmd), "%s/profile/clubs/t2.xml", root);
    remove_tree_file(cmd);
    snprintf(cmd, sizeof(cmd), "%s/profile/clubs/custom_mig.xml", root);
    remove_tree_file(cmd);

    char dir_saves[PATH_MAX], dir_teams[PATH_MAX];
    snprintf(dir_saves, sizeof(dir_saves), "%s/saves", root);
    snprintf(dir_teams, sizeof(dir_teams), "%s/teams", root);
    ASSERT_EQ(0, platform_ensure_dir(dir_saves), "create legacy saves dir");
    ASSERT_EQ(0, platform_ensure_dir(dir_teams), "create legacy teams dir");

    // 2a. Legacy controls.cfg (unversioned)
    char legacy_ctrl[PATH_MAX];
    snprintf(legacy_ctrl, sizeof(legacy_ctrl), "%s/controls.cfg", root);
    fp = fopen(legacy_ctrl, "wb");
    ASSERT_NOT_NULL(fp, "open legacy controls");
    fputs("[player1]\nup = I\n[global]\npause = P\n", fp);
    fclose(fp);

    // 2b. Legacy hall_of_fame.xml (numeric season_id = 77)
    char legacy_hof[PATH_MAX];
    snprintf(legacy_hof, sizeof(legacy_hof), "%s/hall_of_fame.xml", root);
    fp = fopen(legacy_hof, "wb");
    ASSERT_NOT_NULL(fp, "open legacy hall");
    fputs(
        "<hall_of_fame version=\"1\">\n"
        "  <champions season=\"77\" club_id=\"t1\" club=\"Vankkurit\" runner_up=\"Kiri\" "
        "won=\"2\" lost=\"1\" user=\"1\" best=\"Matti\" k=\"1\" l=\"3\" t=\"2\" />\n"
        "</hall_of_fame>\n",
        fp
    );
    fclose(fp);

    // 2c. Legacy saves/season_0.xml (v4 numeric id = 42)
    TeamCatalog stock = {0};
    ASSERT_EQ(0, fill_player_data(&stock, "data/teams.xml"), "load stock teams");
    SeasonConfig scfg = season_config_for_preset(SEASON_PRESET_PLAYOFFS, 2);
    unsigned int seed = 99u;
    Season* leg_s = season_create(&scfg, stock.teams, 2, NULL, 0, 0, &seed);
    ASSERT_NOT_NULL(leg_s, "create season to write as legacy");
    snprintf(leg_s->id, sizeof(leg_s->id), "42");
    char legacy_season[PATH_MAX];
    snprintf(legacy_season, sizeof(legacy_season), "%s/saves/season_0.xml", root);
    ASSERT_EQ(0, season_save(leg_s, legacy_season), "write legacy season_0.xml");
    season_destroy(leg_s);

    // 2d. Legacy teams/.editor.xml: edit t1, remove t2, add custom_mig
    TeamCatalog edited = {0};
    ASSERT_EQ(0, fill_player_data(&edited, "data/teams.xml"), "load copy for legacy editor");
    ASSERT_EQ(0, team_catalog_set_club_name(&edited.teams[0], "Vankkurit Legacy"), "rename t1");
    ASSERT_EQ(0, team_catalog_remove_at(&edited, 1), "remove t2");
    int cloned = team_catalog_add_clone(&edited, 0);
    ASSERT(cloned >= 0, "clone for custom club");
    free(edited.teams[cloned].id);
    edited.teams[cloned].id = strdup("custom_mig");
    ASSERT_EQ(0, team_catalog_set_club_name(&edited.teams[cloned], "Migrated FC"), "name custom club");
    char legacy_editor[PATH_MAX];
    ASSERT_EQ(0, team_catalog_editor_path(legacy_editor, sizeof(legacy_editor), dir_teams), "legacy editor path");
    ASSERT_EQ(0, test_write_legacy_teams_xml(edited.teams, edited.count, legacy_editor), "write legacy .editor.xml");
    clean_player_data(&edited);

    // A place that cannot be written leaves the migration undone, to be tried again: here a file stands where the
    // seasons' folder belongs.
    char blocker[PATH_MAX + 16], profile_dir[PATH_MAX];
    snprintf(profile_dir, sizeof(profile_dir), "%s/profile", root);
    snprintf(blocker, sizeof(blocker), "%s/seasons", profile_dir);
    ASSERT_EQ(0, platform_ensure_dir(profile_dir), "create the profile dir");
    remove(blocker);
    fp = fopen(blocker, "wb");
    ASSERT_NOT_NULL(fp, "a file blocks profile/seasons");
    fclose(fp);
    ASSERT_EQ(1, profile_migrate_from_root(root, "data/teams.xml", 0), "a failed write leaves the migration undone");
    remove(blocker);

    // Run migration!
    ASSERT_EQ(0, profile_migrate_from_root(root, "data/teams.xml", 0), "migration succeeds");

    // Verify all 4 migrated stores:
    char dst_ctrl[PATH_MAX];
    snprintf(dst_ctrl, sizeof(dst_ctrl), "%s/device/controls.cfg", root);
    KeyBindings kb;
    key_config_load_file(dst_ctrl, &kb);
    ASSERT_EQ(PHYS_KEY_I, kb.pads[0].up, "controls migrated to device/controls.cfg");
    ASSERT_EQ(PHYS_KEY_P, kb.pause, "pause key migrated");

    char dst_champs[PATH_MAX];
    snprintf(dst_champs, sizeof(dst_champs), "%s/profile/champions", root);
    HallOfFame migrated_hof;
    ASSERT_EQ(0, hall_of_fame_load_dir(&migrated_hof, dst_champs), "champions migrated to profile/champions");
    ASSERT_EQ(1, migrated_hof.count, "one champion migrated");
    ASSERT_STR_EQ("77", migrated_hof.entries[0].season_id, "champion season_id preserved");
    ASSERT_STR_EQ("Vankkurit", migrated_hof.entries[0].club_name, "champion club preserved");

    char dst_season[PATH_MAX];
    snprintf(dst_season, sizeof(dst_season), "%s/profile/seasons/42.xml", root);
    Season* restored_s = season_load(dst_season, NULL);
    ASSERT_NOT_NULL(restored_s, "legacy season migrated to profile/seasons/42.xml");
    ASSERT_STR_EQ("42", restored_s->id, "migrated season keeps id 42");
    season_destroy(restored_s);

    char dst_clubs[PATH_MAX];
    snprintf(dst_clubs, sizeof(dst_clubs), "%s/profile/clubs", root);
    TeamCatalog migrated_clubs = {0};
    ASSERT_EQ(
        0, fill_player_data_from_profile(&migrated_clubs, "data/teams.xml", dst_clubs),
        "migrated profile/clubs loads cleanly"
    );
    ASSERT_EQ(stock.count, migrated_clubs.count, "12 - 1 tombstoned + 1 added = 12 clubs");
    ASSERT_STR_EQ("Vankkurit Legacy", migrated_clubs.teams[0].name, "t1 override preserved");
    int has_t2 = 0, has_custom = 0;
    for (int i = 0; i < migrated_clubs.count; i++) {
        if (strcmp(migrated_clubs.teams[i].id, "t2") == 0) has_t2 = 1;
        if (strcmp(migrated_clubs.teams[i].id, "custom_mig") == 0) has_custom = 1;
    }
    ASSERT_EQ(0, has_t2, "t2 tombstone suppressed stock club");
    ASSERT_EQ(1, has_custom, "custom_mig club migrated");
    clean_player_data(&migrated_clubs);
    clean_player_data(&stock);

    // Verify idempotency: deleting the migrated season and re-running migration does NOT resurrect it
    remove(dst_season);
    ASSERT_EQ(0, profile_migrate_from_root(root, "data/teams.xml", 0), "second migration is a no-op");
    FILE* check_deleted = fopen(dst_season, "rb");
    ASSERT(check_deleted == NULL, "deleted migrated season is not resurrected on relaunch");

    // Verify legacy files were NEVER deleted
    FILE* check_legacy = fopen(legacy_ctrl, "rb");
    ASSERT_NOT_NULL(check_legacy, "legacy controls.cfg untouched");
    fclose(check_legacy);

    return TEST_PASSED;
}

int test_a_source_that_goes_away_releases_nothing(void)
{
    // A thumb holds the deck's action when a gamepad is picked up: the deck leaves, and its hold with it. The hold was
    // never let go of, so nothing may act as if it was.
    static const InputSource LEAVING[] = {INPUT_SRC_TOUCH, INPUT_SRC_GAMEPAD_0, INPUT_SRC_KEYBOARD_1};
    for (int i = 0; i < 3; i++) {
        InputRouter router;
        input_router_init(&router);
        KeyStates keys;
        memset(&keys, 0, sizeof(keys));
        InputSourceFrame frame;
        memset(&frame, 0, sizeof(frame));
        frame.present[LEAVING[i]] = 1;
        frame.down[LEAVING[i]][KEY_2] = 1;
        input_router_step(&router, &frame, &keys, NULL);
        ASSERT_EQ(1, keys.pressed[0][KEY_2], "a source that arrives pressing is a press");
        memset(&frame, 0, sizeof(frame));
        input_router_step(&router, &frame, &keys, NULL);
        ASSERT_EQ(0, keys.down[0][KEY_2], "gone, it holds nothing");
        ASSERT_EQ(0, keys.released[0][KEY_2], "and it released nothing");
    }
    return TEST_PASSED;
}

int test_log_ring_and_diagnostics_report(void)
{
    const char* log_path = "/tmp/pnb_test_diag_log.txt";
    const char* inv_path = "/tmp/pnb_test_diag_invariant.json";
    remove(log_path);
    remove(inv_path);

    // A line logged before the file is known (a bad argument, the migration) is kept and written with the rest.
    pnb_log(LOG_INFO, "before-the-file");
    pnb_log_open(log_path);
    pnb_log_flush();
    FILE* early = fopen(log_path, "rb");
    ASSERT_NOT_NULL(early, "the log file opens");
    char early_buf[65536];
    early_buf[fread(early_buf, 1, sizeof(early_buf) - 1u, early)] = '\0';
    fclose(early);
    ASSERT(strstr(early_buf, "before-the-file") != NULL, "a line logged before the file opened is in it");

    // Fill past ring capacity (256) and verify oldest lines drop while newest 256 survive in order.
    for (int i = 1; i <= 270; i++) {
        pnb_log(LOG_INFO, "event-%03d", i);
    }
    ASSERT_EQ(PNB_LOG_RING_CAPACITY, pnb_log_line_count(), "ring caps at 256 lines");

    // INFO alone did not flush yet; WARN flushes automatically.
    pnb_log(LOG_WARN, "audio-warn-check");
    FILE* lf = fopen(log_path, "rb");
    ASSERT_NOT_NULL(lf, "WARN automatically flushed log file to disk");
    char file_buf[4096];
    size_t flen = fread(file_buf, 1, sizeof(file_buf) - 1u, lf);
    fclose(lf);
    file_buf[flen] = '\0';
    ASSERT(strstr(file_buf, "event-001") == NULL, "oldest overwritten entry evicted from ring");
    ASSERT(strstr(file_buf, "event-016") != NULL, "oldest retained entry present");

    // Write a fake invariant dump and build a diagnostics report.
    FILE* inv = fopen(inv_path, "wb");
    ASSERT_NOT_NULL(inv, "open temp invariant file");
    fputs("{\"failure_reason\": \"test-invariant\"}\n", inv);
    fclose(inv);

    InputRouter router;
    input_router_init(&router);
    router.present[INPUT_SRC_KEYBOARD_1] = 1;
    router.present[INPUT_SRC_GAMEPAD_0] = 1;
    KeyBindings kb;
    key_config_set_defaults(&kb);

    const DiagnosticsSnapshot snap = {
        .version = "1.6rc1",
        .platform = pnb_platform_name(),
        .surface = {.width_px = 1920, .height_px = 1080, .px_per_reference = 1.0f},
        .sound_enabled = 1,
        .language = LANG_EN,
        .router = &router,
        .bindings = &kb,
        .invariant_path = inv_path,
    };

    char* report = (char*)malloc(65536u);
    ASSERT_NOT_NULL(report, "allocate report buffer");
    size_t rlen = diagnostics_build_report(&snap, report, 65536u);
    ASSERT(rlen > 0u, "report built");
    ASSERT(strstr(report, "version: 1.6rc1") != NULL, "report includes version");
    ASSERT(strstr(report, "surface: 1920x1080 px") != NULL, "report includes surface");
    ASSERT(strstr(report, "language: en") != NULL, "report includes language");
    ASSERT(strstr(report, "gamepads=1") != NULL, "report includes active input devices");
    ASSERT(strstr(report, "audio-warn-check") != NULL, "report includes log ring");
    ASSERT(strstr(report, "test-invariant") != NULL, "report includes invariant dump when present");
    // Profile data must never appear in the diagnostics report.
    ASSERT(strstr(report, "Vankkurit") == NULL, "report omits profile club names");
    ASSERT(strstr(report, "<season") == NULL, "report omits profile season XML");

    // Without an invariant file, report cleanly notes "none".
    remove(inv_path);
    diagnostics_build_report(&snap, report, 65536u);
    ASSERT(strstr(report, "--- Invariant Dump ---\nnone\n") != NULL, "missing invariant reported cleanly as none");

    free(report);
    remove(log_path);
    pnb_log_open(NULL);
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
    ASSERT_EQ(INPUT_DEVICE_KEYBOARD, (int)profile.pad_device[0], "pad 0 defaults to keyboard");
    ASSERT_EQ(INPUT_DEVICE_KEYBOARD, (int)profile.pad_device[1], "pad 1 defaults to keyboard");

    // Per-pad independent device switching
    input_profile_set_pad_device(&profile, 0, INPUT_DEVICE_GAMEPAD);
    ASSERT_EQ(INPUT_DEVICE_GAMEPAD, (int)profile.pad_device[0], "pad 0 switched to gamepad");
    ASSERT_EQ(INPUT_DEVICE_KEYBOARD, (int)profile.pad_device[1], "pad 1 stays keyboard");
    input_profile_set_pad_device(&profile, 1, INPUT_DEVICE_TOUCH);
    ASSERT_EQ(INPUT_DEVICE_TOUCH, (int)profile.pad_device[1], "pad 1 switched to touch");

    // key_config_is_bound reflects bindings purely
    ASSERT_EQ(1, key_config_is_bound(&bindings, PHYS_KEY_ENTER), "Enter is bound by default");
    ASSERT_EQ(1, key_config_is_bound(&bindings, PHYS_KEY_ESCAPE), "Escape is bound as pause by default");
    ASSERT_EQ(0, key_config_is_bound(&bindings, PHYS_KEY_F12), "F12 is unbound by default");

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

int test_gamepad_slots_survive_disconnect_and_reconnect(void)
{
    GamepadSlotMap map = {0};
    InputRouter router;
    input_router_init(&router);
    int indices[GAMEPAD_MAX_SLOTS];
    gamepad_sync_slots(&map, (int[]){2, 5}, 2, 0, indices);
    input_router_set_match_routing(&router, INPUT_SRC_GAMEPAD_0, INPUT_SRC_NONE);
    const unsigned int reserved = input_router_reserved_gamepad_slots(&router);

    gamepad_sync_slots(&map, (int[]){5, 6}, 2, reserved, indices);
    ASSERT_EQ(-1, indices[0], "the unplugged player's seat stays empty");
    ASSERT_EQ(0, indices[1], "the other pad stays in its slot");
    ASSERT_EQ(1, indices[2], "a new pad cannot fill the reserved seat");

    gamepad_sync_slots(&map, (int[]){2, 5, 6}, 3, reserved, indices);
    ASSERT_EQ(0, indices[0], "the same host ID reconnects to its original seat");
    ASSERT_EQ(1, indices[1], "reconnecting does not shift other pads");

    input_router_clear_match_routing(&router);
    gamepad_sync_slots(&map, (int[]){5, 6, 8}, 3, input_router_reserved_gamepad_slots(&router), indices);
    ASSERT_EQ(2, indices[0], "back in menus, an old seat is available to new pads");
    return TEST_PASSED;
}

int test_input_router_mixed_devices_kb_slot_and_edges(void)
{
    InputRouter router;
    KeyStates keys;
    InputProfile profile;
    KeyBindings bindings;
    key_config_set_defaults(&bindings);
    input_router_init(&router);
    init_input(&keys);
    input_profile_set_defaults(&profile);

    // 1. Unrouted menu mode: Keyboard 1 + Gamepad 0 compose onto Pad 0; Gamepad 0 tracks last_active_source.
    InputSourceFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.present[INPUT_SRC_KEYBOARD_1] = 1;
    frame.present[INPUT_SRC_KEYBOARD_2] = 1;
    frame.present[INPUT_SRC_GAMEPAD_0] = 1;
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 1;

    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(1, router.pressed[INPUT_SRC_GAMEPAD_0][KEY_RIGHT], "per-source pressed edge fires on Gamepad 0");
    ASSERT_EQ(0, router.pressed[INPUT_SRC_KEYBOARD_1][KEY_RIGHT], "Keyboard 1 has no pressed edge");
    ASSERT_EQ(1, keys.down[0][KEY_RIGHT], "unrouted Gamepad 0 feeds Pad 0");
    ASSERT_EQ(INPUT_SRC_GAMEPAD_0, (int)router.last_active_source, "last_active_source tracks Gamepad 0");
    ASSERT_EQ(INPUT_DEVICE_GAMEPAD, (int)profile.pad_device[0], "unrouted profile switches Pad 0 to gamepad");

    // Release Gamepad 0 RIGHT -> released edge fires only on Gamepad 0
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_RIGHT] = 0;
    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(1, router.released[INPUT_SRC_GAMEPAD_0][KEY_RIGHT], "per-source released edge fires on Gamepad 0");
    ASSERT_EQ(1, keys.released[0][KEY_RIGHT], "logical Pad 0 sees released edge");

    // 2. Explicit mixed-device 2P routing: Keyboard 1 -> Pad 0 (P1), Gamepad 0 -> Pad 1 (P2)!
    input_router_set_match_routing(&router, INPUT_SRC_KEYBOARD_1, INPUT_SRC_GAMEPAD_0);
    ASSERT_EQ(1, router.routing_active, "match routing active");

    memset(&frame, 0, sizeof(frame));
    frame.present[INPUT_SRC_KEYBOARD_1] = 1;
    frame.present[INPUT_SRC_KEYBOARD_2] = 1;
    frame.present[INPUT_SRC_GAMEPAD_0] = 1;
    frame.down[INPUT_SRC_KEYBOARD_1][KEY_UP] = 1;
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_2] = 1;
    frame.down[INPUT_SRC_KEYBOARD_2][KEY_DOWN] = 1; // unassigned in this match -> ignored!
    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(1, keys.down[0][KEY_UP], "Keyboard 1 drives Pad 0");
    ASSERT_EQ(0, keys.down[0][KEY_2], "Gamepad 0 no longer collides with Pad 0");
    ASSERT_EQ(1, keys.down[1][KEY_2], "Gamepad 0 drives Pad 1 cleanly in mixed 2P");
    ASSERT_EQ(0, keys.down[1][KEY_DOWN], "unassigned Keyboard 2 does not bleed into Pad 1");
    ASSERT_EQ(INPUT_DEVICE_KEYBOARD, (int)profile.pad_device[0], "the step derives routed Pad 0: keyboard");
    ASSERT_EQ(INPUT_DEVICE_GAMEPAD, (int)profile.pad_device[1], "and routed Pad 1: gamepad");

    // Cardinal preference follows routed pad (Pad 0 cardinal=1 batting, Pad 1 cardinal=0 fielding -> Gamepad 0 gets 0!)
    const int pad_cardinal[HUMAN_PAD_COUNT] = {1, 0};
    ASSERT_EQ(
        0, input_router_gamepad_cardinal(&router, 0, pad_cardinal), "routed Gamepad 0 inherits Pad 1 fielding 8-way"
    );
    ASSERT_EQ(1, input_router_gamepad_cardinal(&router, 1, pad_cardinal), "unassigned Gamepad 1 defaults to cardinal");

    frame.present[INPUT_SRC_GAMEPAD_0] = 0;
    frame.down[INPUT_SRC_KEYBOARD_1][KEY_UP] = 0;
    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(0, keys.down[1][KEY_2], "a disconnected pad cannot hold an action");
    ASSERT_EQ(0, keys.released[1][KEY_2], "disconnect is not a deliberate release");
    ASSERT_EQ(1, keys.released[0][KEY_UP], "another player's release is unaffected");

    // 4. Localized source labels
    char lbl[96];
    input_source_format_label(INPUT_SRC_KEYBOARD_1, &bindings, LANG_FI, lbl, sizeof(lbl));
    ASSERT(strstr(lbl, "Näppäimistö 1") != NULL, "FI Keyboard 1 label formatted");
    input_source_format_label(INPUT_SRC_GAMEPAD_0, &bindings, LANG_EN, lbl, sizeof(lbl));
    ASSERT(strcmp(lbl, "Gamepad 1") == 0, "EN Gamepad 1 label formatted");

    // 5. Clear match routing restores unrouted menu behavior
    input_router_clear_match_routing(&router);
    ASSERT_EQ(0, router.routing_active, "routing cleared");
    frame.present[INPUT_SRC_GAMEPAD_0] = 1;
    frame.present[INPUT_SRC_GAMEPAD_1] = 1;
    frame.down[INPUT_SRC_GAMEPAD_0][KEY_HOME] = frame.pause_down = 1;
    frame.down[INPUT_SRC_GAMEPAD_1][KEY_2] = 1;
    input_router_step(&router, &frame, &keys, &profile);
    frame.present[INPUT_SRC_GAMEPAD_0] = frame.pause_down = 0;
    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(0, any_human_released(&keys, KEY_HOME), "unplug is not Pause");
    ASSERT_EQ(0, any_human_released(&keys, KEY_2), "moving the other pad does not confirm");
    ASSERT_EQ(0, keys.pressed[0][KEY_2], "the held action was not pressed again");
    frame.down[INPUT_SRC_GAMEPAD_1][KEY_2] = 0;
    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(1, keys.released[0][KEY_2], "the remaining pad can still confirm");

    input_router_set_match_routing(&router, INPUT_SRC_TOUCH, INPUT_SRC_KEYBOARD_2);
    frame = (InputSourceFrame){0};
    frame.present[INPUT_SRC_TOUCH] = frame.present[INPUT_SRC_KEYBOARD_2] = 1;
    frame.down[INPUT_SRC_TOUCH][KEY_2] = frame.down[INPUT_SRC_KEYBOARD_2][KEY_2] = 1;
    input_router_step(&router, &frame, &keys, &profile);
    frame.down[INPUT_SRC_TOUCH][KEY_2] = frame.down[INPUT_SRC_KEYBOARD_2][KEY_2] = 0;
    frame.cancelled[INPUT_SRC_TOUCH][KEY_2] = 1;
    input_router_step(&router, &frame, &keys, &profile);
    ASSERT_EQ(0, keys.down[0][KEY_2], "cancelling touch clears the logical hold");
    ASSERT_EQ(0, keys.released[0][KEY_2], "cancelled touch is not a completed tap");
    ASSERT_EQ(0, router.released[INPUT_SRC_TOUCH][KEY_2], "a cancelled touch is not a menu confirm either");
    ASSERT_EQ(1, keys.released[1][KEY_2], "the other player can still finish a real tap");
    return TEST_PASSED;
}

int test_kit_atlas_parsing_clash_and_uv_islands(void)
{
    // 1. Hex parsing & pattern parsing
    KitColor col = {0, 0, 0};
    ASSERT_EQ(1, kit_parse_hex_color("#16489a", &col), "parses #rrggbb");
    ASSERT_EQ(0x16, (int)col.r, "R parsed");
    ASSERT_EQ(0x48, (int)col.g, "G parsed");
    ASSERT_EQ(0x9a, (int)col.b, "B parsed");
    ASSERT_EQ(1, kit_parse_hex_color("f0c419", &col), "parses rrggbb without #");
    ASSERT_EQ(0xf0, (int)col.r, "R without #");
    ASSERT_EQ(0, kit_parse_hex_color("#123", &col), "rejects short hex");
    ASSERT_EQ(0, kit_parse_hex_color("#zzzzzz", &col), "rejects non-hex");
    ASSERT_EQ(0, kit_parse_hex_color(NULL, &col), "rejects NULL");

    ASSERT_EQ(KIT_PATTERN_SOLID, (int)kit_parse_pattern("solid"), "parses solid");
    ASSERT_EQ(KIT_PATTERN_PINSTRIPE, (int)kit_parse_pattern("pinstripe"), "parses pinstripe");
    ASSERT_EQ(KIT_PATTERN_HOOPS, (int)kit_parse_pattern("hoops"), "parses hoops");
    ASSERT_EQ(KIT_PATTERN_WIDE_STRIPE, (int)kit_parse_pattern("wide_stripe"), "parses wide_stripe");
    ASSERT_EQ(KIT_PATTERN_SOLID, (int)kit_parse_pattern("unknown"), "unknown falls back to solid");

    // 2. Resolve a clash from authored kits only.
    TeamData clubs[2] = {
        {.kit = {.jersey = {190, 25, 30}}, .alternate_kit = {.jersey = {248, 248, 248}}},
        {.kit = {.jersey = {200, 30, 30}}, .alternate_kit = {.jersey = {210, 35, 40}}},
    };
    TeamKit match_kits[2];
    kit_resolve_matchup(clubs, 2, 0, 1, match_kits);
    ASSERT_EQ(248, match_kits[0].jersey.r, "the host changes when both visitor kits clash with its home kit");
    ASSERT_EQ(200, match_kits[1].jersey.r, "the visitor keeps its home kit if it now contrasts");

    clubs[0].alternate_kit.jersey = (KitColor){220, 40, 45};
    kit_resolve_matchup(clubs, 2, 0, 1, match_kits);
    ASSERT_EQ(220, match_kits[0].jersey.r, "all-red custom clubs use the best available contrast");
    ASSERT_EQ(200, match_kits[1].jersey.r, "an unresolvable clash does not invent a third kit");

    // 3. UV island synthesis across all 10 disjoint boxes + joker harlequin pattern
    const int atlas_sz = KIT_ATLAS_DEFAULT_SIZE;
    unsigned char* rgba = (unsigned char*)malloc((size_t)atlas_sz * (size_t)atlas_sz * 4u);
    ASSERT_NOT_NULL(rgba, "allocated 256x256 RGBA buffer");

    TeamKit custom = {
        .jersey = {10, 200, 30},
        .jersey_stripe = {240, 240, 10},
        .sleeves = {20, 40, 220},
        .pants = {180, 30, 180},
        .pants_panel = {250, 120, 10},
        .helmet = {60, 70, 80},
        .collar = {220, 20, 60},
        .pattern = KIT_PATTERN_SOLID,
        .pants_pinstripe = 0,
    };
    kit_synthesize_rgba(&custom, 0, atlas_sz, rgba);

    // Helper macro to sample pixel at normalized PNG (u, py)
#define SAMPLE_PX(u, py, ch)                                                                                           \
    rgba                                                                                                               \
        [((size_t)((int)((py) * (atlas_sz - 1))) * (size_t)atlas_sz + (size_t)((int)((u) * (atlas_sz - 1)))) * 4u +    \
         (ch)]

    // Torso (0.25, 0.25) -> jersey green
    ASSERT_EQ(10, (int)SAMPLE_PX(0.25f, 0.25f, 0), "torso R matches jersey");
    ASSERT_EQ(200, (int)SAMPLE_PX(0.25f, 0.25f, 1), "torso G matches jersey");
    // Sleeves (0.70, 0.40) -> blue
    ASSERT_EQ(220, (int)SAMPLE_PX(0.70f, 0.40f, 2), "sleeves B matches sleeves");
    // Pants (0.15, 0.75) -> magenta
    ASSERT_EQ(180, (int)SAMPLE_PX(0.15f, 0.75f, 0), "pants R matches pants");
    // Pants side panel (0.44, 0.75) -> orange
    ASSERT_EQ(250, (int)SAMPLE_PX(0.44f, 0.75f, 0), "pants panel R matches pants_panel");
    // Helmet (0.90, 0.65) -> slate
    ASSERT_EQ(60, (int)SAMPLE_PX(0.90f, 0.65f, 0), "helmet R matches helmet");
    // Collar (0.90, 0.90) -> crimson
    ASSERT_EQ(220, (int)SAMPLE_PX(0.90f, 0.90f, 0), "collar R matches collar");
    // Alpha opaque everywhere
    ASSERT_EQ(255, (int)SAMPLE_PX(0.25f, 0.25f, 3), "atlas alpha is opaque");

    // Pinstripe pattern mixes jersey + stripe colors in torso island
    TeamKit striped = custom;
    striped.pattern = KIT_PATTERN_PINSTRIPE;
    kit_synthesize_rgba(&striped, 0, atlas_sz, rgba);
    int saw_base = 0, saw_stripe = 0;
    for (int x = 8; x < 64; x++) {
        const unsigned char* px = &rgba[(32u * (size_t)atlas_sz + (size_t)x) * 4u];
        if (px[0] == 10 && px[1] == 200) saw_base = 1;
        if (px[0] == 240 && px[1] == 240) saw_stripe = 1;
    }
    ASSERT_EQ(1, saw_base, "pinstripe torso contains base jersey color");
    ASSERT_EQ(1, saw_stripe, "pinstripe torso contains jersey_stripe color");

    // Joker atlas produces the classic white + navy + crimson harlequin diamond torso while keeping club sleeves
    kit_synthesize_rgba(&custom, 1, atlas_sz, rgba);
    int saw_white = 0, saw_navy = 0, saw_crimson = 0;
    for (int y = 8; y < 120; y++) {
        for (int x = 8; x < 120; x++) {
            const unsigned char* px = &rgba[((size_t)y * (size_t)atlas_sz + (size_t)x) * 4u];
            if (px[0] == 250 && px[1] == 250 && px[2] == 250) saw_white = 1;
            if (px[0] == 36 && px[1] == 62 && px[2] == 148) saw_navy = 1;
            if (px[0] == 206 && px[1] == 26 && px[2] == 82) saw_crimson = 1;
        }
    }
    ASSERT_EQ(1, saw_white, "joker harlequin contains white field");
    ASSERT_EQ(1, saw_navy, "joker harlequin contains navy diamonds");
    ASSERT_EQ(1, saw_crimson, "joker harlequin contains crimson diamonds");
    ASSERT_EQ(220, (int)SAMPLE_PX(0.70f, 0.40f, 2), "joker keeps club sleeve color");

#undef SAMPLE_PX
    free(rgba);

    // Format hex color & pattern name round-trip helpers used by Clubs Editor / XML writer.
    char hex[8];
    kit_format_hex_color((KitColor){0x1A, 0x05, 0xFF}, hex);
    ASSERT_STR_EQ("#1a05ff", hex, "kit_format_hex_color formats lowercase #rrggbb");
    ASSERT_STR_EQ("pinstripe", kit_pattern_name(KIT_PATTERN_PINSTRIPE), "pinstripe pattern name");
    ASSERT_STR_EQ("hoops", kit_pattern_name(KIT_PATTERN_HOOPS), "hoops pattern name");
    ASSERT_STR_EQ("wide_stripe", kit_pattern_name(KIT_PATTERN_WIDE_STRIPE), "wide_stripe pattern name");
    ASSERT_STR_EQ("solid", kit_pattern_name(KIT_PATTERN_SOLID), "solid pattern name");

    return TEST_PASSED;
}

// The Escape that cancels a binding, or the Enter that names a club, is held past the tick the field closes: it stays
// the field's until it lifts, so the screen under the field never sees it pressed or released.
int test_a_key_a_field_took_stays_the_fields_until_it_lifts(void)
{
    unsigned char held[PHYS_KEY_COUNT] = {0};
    unsigned char down[PHYS_KEY_COUNT] = {0};

    // A key held before the field opens still commands; one held while it is open is the field's.
    down[PHYS_KEY_UP] = 1;
    raw_input_keep_field_keys(held, down, 0);
    ASSERT_EQ(1, down[PHYS_KEY_UP], "a key held while no field takes keys commands");
    down[PHYS_KEY_ESCAPE] = 1;
    raw_input_keep_field_keys(held, down, 1);
    ASSERT_EQ(0, down[PHYS_KEY_ESCAPE], "the field takes the Escape");
    ASSERT_EQ(0, down[PHYS_KEY_UP], "and every key down while it takes keys");

    // The field has closed; both keys are still held, and still the field's.
    down[PHYS_KEY_UP] = 1;
    down[PHYS_KEY_ESCAPE] = 1;
    raw_input_keep_field_keys(held, down, 0);
    ASSERT_EQ(0, down[PHYS_KEY_ESCAPE], "the Escape that closed the field stays the field's while held");
    ASSERT_EQ(0, down[PHYS_KEY_UP], "so does a key held through it");

    // Lifted, then pressed again, a key commands once more.
    raw_input_keep_field_keys(held, down, 0); // nothing down: both lift
    down[PHYS_KEY_ESCAPE] = 1;
    raw_input_keep_field_keys(held, down, 0);
    ASSERT_EQ(1, down[PHYS_KEY_ESCAPE], "pressed again after it lifted, Escape steps back");
    return TEST_PASSED;
}

int test_raw_input_utf8_text_editing_and_xml_filtering(void)
{
    RawInputState raw;
    raw_input_clear(&raw);

    char buf[64] = "Pata";
    // Append Nordic UTF-8 'ä' (0xE4), 's', XML '<' (must be rejected), and 'ä' again.
    raw_input_push_codepoint(&raw, 0x00E4u);
    raw_input_push_codepoint(&raw, 's');
    raw_input_push_codepoint(&raw, '<');
    raw_input_push_codepoint(&raw, '>');
    raw_input_push_codepoint(&raw, 0x00E4u);
    ASSERT_EQ(1, raw_input_edit_text(buf, sizeof(buf), 18, &raw), "text modified");
    ASSERT_STR_EQ("Pataäsä", buf, "Nordic UTF-8 appended and XML delimiters filtered");

    // Backspace deletes the full 2-byte UTF-8 'ä' cleanly (not half a byte sequence!).
    raw_input_clear(&raw);
    raw_input_push_key(&raw, PHYS_KEY_BACKSPACE);
    ASSERT_EQ(1, raw_input_edit_text(buf, sizeof(buf), 18, &raw), "backspace modifies text");
    ASSERT_STR_EQ("Pataäs", buf, "UTF-8 backspace removes whole multibyte codepoint");

    // Respect max_codepoints limit.
    raw_input_clear(&raw);
    raw_input_push_codepoint(&raw, 'X');
    raw_input_push_codepoint(&raw, 'Y');
    ASSERT_EQ(0, raw_input_edit_text(buf, sizeof(buf), 6, &raw), "max_codepoints cap prevents overflow");
    ASSERT_STR_EQ("Pataäs", buf, "buffer unchanged when at max_codepoints");

    // WASM DOM e->key UTF-8 string helper pushes single multibyte Nordic character cleanly and ignores key names.
    raw_input_clear(&raw);
    raw_input_push_utf8(&raw, "Enter"); // multi-char key name -> ignored
    raw_input_push_utf8(&raw, "Ö"); // single 2-byte UTF-8 codepoint -> accepted
    ASSERT_EQ(1, raw_input_edit_text(buf, sizeof(buf), 18, &raw), "raw_input_push_utf8 appends Ö");
    ASSERT_STR_EQ("PataäsÖ", buf, "DOM UTF-8 helper appends single Nordic character and ignores key names");

    return TEST_PASSED;
}
