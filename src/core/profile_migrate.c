#include "profile_migrate.h"

#include <stdio.h>
#include <string.h>
#include "fill_player_data.h"
#include "hall_of_fame.h"
#include "key_config.h"
#include "platform.h"
#include "season.h"

#define LEGACY_SEASON_SLOTS 5

static int path_exists(const char* path)
{
    if (!path || path[0] == '\0') return 0;
    FILE* fp = fopen(path, "rb");
    if (!fp) return 0;
    fclose(fp);
    return 1;
}

static int join_path(char* out, size_t max_len, const char* base, const char* rel)
{
    int written = snprintf(out, max_len, "%s/%s", base, rel);
    return (written < 0 || (size_t)written >= max_len) ? 1 : 0;
}

static int has_legacy_teams(const char* legacy_teams_dir)
{
    char path[PATH_MAX];
    if (!team_catalog_editor_path(path, sizeof(path), legacy_teams_dir) && path_exists(path)) return 1;
    if (!join_path(path, sizeof(path), legacy_teams_dir, "teams.xml") && path_exists(path)) return 1;
    char names[1][256];
    return platform_list_xml_files(legacy_teams_dir, names, 1) > 0;
}

static int has_any_legacy_data(const char* root_dir, int is_wasm)
{
    char path[PATH_MAX];
    if (!join_path(path, sizeof(path), root_dir, "controls.cfg") && path_exists(path)) return 1;
    if (!join_path(path, sizeof(path), root_dir, "hall_of_fame.xml") && path_exists(path)) return 1;
    for (int slot = 0; slot < LEGACY_SEASON_SLOTS; slot++) {
        int written = is_wasm ? snprintf(path, sizeof(path), "%s/season_%d.xml", root_dir, slot)
                              : snprintf(path, sizeof(path), "%s/saves/season_%d.xml", root_dir, slot);
        if (written > 0 && (size_t)written < sizeof(path) && path_exists(path)) return 1;
    }
    if (!join_path(path, sizeof(path), root_dir, "teams") && has_legacy_teams(path)) return 1;
    return 0;
}

static void commit_migrated_file(const char* dst, const char* staged)
{
#ifdef __EMSCRIPTEN__
    // Make newly migrated files immediately visible in MEMFS for app_init_core on the first boot,
    // while still committing them asynchronously to IDBFS.
    if (rename(staged, dst) == 0) {
        platform_commit_file(dst, dst);
    } else {
        remove(staged);
    }
#else
    platform_commit_file(dst, staged);
#endif
}

static void migrate_controls(const char* root_dir)
{
    char src[PATH_MAX], device_dir[PATH_MAX], dst[PATH_MAX], staged[PATH_MAX];
    if (join_path(src, sizeof(src), root_dir, "controls.cfg") || !path_exists(src)) return;
    if (join_path(device_dir, sizeof(device_dir), root_dir, "device") ||
        join_path(dst, sizeof(dst), device_dir, "controls.cfg") || path_exists(dst)) {
        return;
    }
    if (platform_ensure_dir(device_dir) != 0 || platform_get_staging_path(staged, sizeof(staged), dst) != 0) return;
    KeyBindings kb;
    key_config_load_file(src, &kb);
    if (key_config_save_file(staged, &kb) == 0) {
        commit_migrated_file(dst, staged);
    } else {
        remove(staged);
    }
}

static void migrate_champions(const char* root_dir)
{
    char src[PATH_MAX], champs_dir[PATH_MAX];
    if (join_path(src, sizeof(src), root_dir, "hall_of_fame.xml") || !path_exists(src)) return;
    if (join_path(champs_dir, sizeof(champs_dir), root_dir, "profile/champions")) return;

    HallOfFame hall;
    if (hall_of_fame_load(&hall, src) != 0 || hall.count <= 0) return;
    if (platform_ensure_dir(champs_dir) != 0) return;

    for (int i = 0; i < hall.count; i++) {
        HallOfFameEntry entry = hall.entries[i];
        if (entry.season_id[0] == '\0') continue;
        char dst[PATH_MAX];
        int written = snprintf(dst, sizeof(dst), "%s/%s.xml", champs_dir, entry.season_id);
        if (written < 0 || (size_t)written >= sizeof(dst) || path_exists(dst)) continue;
        if (entry.crowned_at <= 0) entry.crowned_at = (long long)(i + 1);
        hall_of_fame_save_entry_to_dir(&entry, champs_dir);
    }
}

static void migrate_seasons(const char* root_dir, int is_wasm)
{
    char seasons_dir[PATH_MAX];
    if (join_path(seasons_dir, sizeof(seasons_dir), root_dir, "profile/seasons")) return;

    for (int slot = 0; slot < LEGACY_SEASON_SLOTS; slot++) {
        char src[PATH_MAX];
        int written = is_wasm ? snprintf(src, sizeof(src), "%s/season_%d.xml", root_dir, slot)
                              : snprintf(src, sizeof(src), "%s/saves/season_%d.xml", root_dir, slot);
        if (written < 0 || (size_t)written >= sizeof(src) || !path_exists(src)) continue;

        SeasonLoadStatus status = SEASON_LOAD_INVALID;
        Season* s = season_load(src, &status);
        if (!s) continue;

        char dst[PATH_MAX], staged[PATH_MAX];
        written = snprintf(dst, sizeof(dst), "%s/%s.xml", seasons_dir, s->id);
        if (written > 0 && (size_t)written < sizeof(dst) && !path_exists(dst)) {
            if (s->updated_at <= 0) {
                long long mt = platform_file_mtime(src);
                s->updated_at = mt > 0 ? mt : (long long)(slot + 1);
            }
            if (platform_ensure_dir(seasons_dir) == 0 && platform_get_staging_path(staged, sizeof(staged), dst) == 0) {
                if (season_save(s, staged) == 0) {
                    commit_migrated_file(dst, staged);
                } else {
                    remove(staged);
                }
            }
        }
        season_destroy(s);
    }
}

static int find_club_by_id(const TeamCatalog* cat, const char* id)
{
    if (!cat || !cat->teams || !id) return -1;
    for (int i = 0; i < cat->count; i++) {
        if (cat->teams[i].id && strcmp(cat->teams[i].id, id) == 0) return i;
    }
    return -1;
}

static void migrate_clubs(const char* root_dir, const char* base_teams_xml)
{
    if (!base_teams_xml || base_teams_xml[0] == '\0') return;
    char legacy_dir[PATH_MAX], clubs_dir[PATH_MAX];
    if (join_path(legacy_dir, sizeof(legacy_dir), root_dir, "teams") || !has_legacy_teams(legacy_dir)) return;
    if (join_path(clubs_dir, sizeof(clubs_dir), root_dir, "profile/clubs")) return;

    char existing[1][256];
    if (platform_list_dir_xml_files(clubs_dir, existing, 1) > 0) return;

    TeamCatalog stock = {0};
    TeamCatalog legacy = {0};
    if (fill_player_data(&stock, base_teams_xml) != 0) return;
    if (fill_player_data_with_user_dir(&legacy, base_teams_xml, legacy_dir) != 0) {
        clean_player_data(&stock);
        return;
    }

    if (platform_ensure_dir(clubs_dir) == 0) {
        for (int i = 0; i < legacy.count; i++) {
            const TeamData* club = &legacy.teams[i];
            if (!club->id || club->id[0] == '\0') continue;
            const int stock_idx = find_club_by_id(&stock, club->id);
            if (stock_idx >= 0 && team_data_equal(club, &stock.teams[stock_idx])) continue;

            char dst[PATH_MAX], staged[PATH_MAX];
            int written = snprintf(dst, sizeof(dst), "%s/%s.xml", clubs_dir, club->id);
            if (written < 0 || (size_t)written >= sizeof(dst) || path_exists(dst)) continue;
            if (platform_get_staging_path(staged, sizeof(staged), dst) != 0) continue;
            if (club_save_file(club, staged) == 0) {
                commit_migrated_file(dst, staged);
            } else {
                remove(staged);
            }
        }
        for (int i = 0; i < stock.count; i++) {
            const TeamData* base = &stock.teams[i];
            if (!base->id || base->id[0] == '\0') continue;
            if (find_club_by_id(&legacy, base->id) >= 0) continue;

            char dst[PATH_MAX], staged[PATH_MAX];
            int written = snprintf(dst, sizeof(dst), "%s/%s.xml", clubs_dir, base->id);
            if (written < 0 || (size_t)written >= sizeof(dst) || path_exists(dst)) continue;
            if (platform_get_staging_path(staged, sizeof(staged), dst) != 0) continue;
            if (club_save_tombstone(base->id, staged) == 0) {
                commit_migrated_file(dst, staged);
            } else {
                remove(staged);
            }
        }
    }

    clean_player_data(&legacy);
    clean_player_data(&stock);
}

int profile_migrate_from_root(const char* root_dir, const char* base_teams_xml, int is_wasm)
{
    if (!root_dir || root_dir[0] == '\0') return -1;

    char profile_dir[PATH_MAX], marker[PATH_MAX];
    if (join_path(profile_dir, sizeof(profile_dir), root_dir, "profile") ||
        join_path(marker, sizeof(marker), profile_dir, ".migrated")) {
        return -1;
    }
    if (path_exists(marker)) return 0;
    if (!has_any_legacy_data(root_dir, is_wasm)) return 0;

    migrate_controls(root_dir);
    migrate_champions(root_dir);
    migrate_seasons(root_dir, is_wasm);
    migrate_clubs(root_dir, base_teams_xml);

    if (platform_ensure_dir(profile_dir) == 0) {
        FILE* fp = fopen(marker, "wb");
        if (fp) {
            fputs("1\n", fp);
            fclose(fp);
            platform_commit_file(marker, marker);
        }
    }
    return 0;
}

void profile_migrate_if_needed(const char* base_teams_xml)
{
    char root_dir[PATH_MAX];
    if (platform_get_root_dir(root_dir, sizeof(root_dir)) != 0) return;
#ifdef __EMSCRIPTEN__
    const int is_wasm = 1;
#else
    const int is_wasm = 0;
#endif
    profile_migrate_from_root(root_dir, base_teams_xml, is_wasm);
}
