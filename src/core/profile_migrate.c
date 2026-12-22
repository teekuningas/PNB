#include "profile_migrate.h"

#include <stdio.h>
#include <string.h>
#include "fill_player_data.h"
#include "hall_of_fame.h"
#include "key_config.h"
#include "log.h"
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

// Every step below answers one question: is it done? A step is done when nothing is left to write, whether it wrote it
// now, found it written, or found nothing it could read. Only a failed write leaves it undone, to be tried again.

static int commit_migrated_file(const char* dst, const char* staged)
{
#ifdef __EMSCRIPTEN__
    // The game reads its profile right after this, so the file takes its place in memory now; the browser's own store
    // follows when it can.
    if (rename(staged, dst) != 0) {
        remove(staged);
        return 0;
    }
    return platform_commit_file(dst, dst) != WRITE_FAILED;
#else
    return platform_commit_file(dst, staged) != WRITE_FAILED;
#endif
}

// A record already in the new layout is the player's own by now, and stays.
static int migrate_record(const char* dir, const char* id, RecordWriter write, const void* record)
{
    char dst[PATH_MAX], staged[PATH_MAX];
    if (platform_record_path(dst, sizeof(dst), dir, id) != 0) {
        pnb_log(LOG_WARN, "Migration: a record whose id cannot name a file stays in the old layout");
        return 1;
    }
    if (path_exists(dst)) return 1;
    if (platform_stage_record(dst, staged, dir, id, write, record) != 0) return 0;
    return commit_migrated_file(dst, staged);
}

static int migrate_controls(const char* root_dir)
{
    char src[PATH_MAX], device_dir[PATH_MAX], dst[PATH_MAX], staged[PATH_MAX];
    if (join_path(src, sizeof(src), root_dir, "controls.cfg") || !path_exists(src)) return 1;
    if (join_path(device_dir, sizeof(device_dir), root_dir, "device") ||
        join_path(dst, sizeof(dst), device_dir, "controls.cfg")) {
        return 0;
    }
    if (path_exists(dst)) return 1;
    if (platform_ensure_dir(device_dir) != 0 || platform_get_staging_path(staged, sizeof(staged), dst) != 0) return 0;
    KeyBindings kb;
    key_config_load_file(src, &kb);
    if (key_config_save_file(staged, &kb) != 0) {
        remove(staged);
        return 0;
    }
    return commit_migrated_file(dst, staged);
}

static int migrate_champions(const char* root_dir)
{
    char src[PATH_MAX], champs_dir[PATH_MAX];
    if (join_path(src, sizeof(src), root_dir, "hall_of_fame.xml") || !path_exists(src)) return 1;
    if (join_path(champs_dir, sizeof(champs_dir), root_dir, "profile/champions")) return 0;

    HallOfFame hall;
    if (hall_of_fame_load(&hall, src) != 0) {
        pnb_log(LOG_WARN, "Migration: the old Hall of Fame cannot be read");
        return 1;
    }
    int done = 1;
    for (int i = 0; i < hall.count; i++) {
        HallOfFameEntry entry = hall.entries[i];
        if (entry.crowned_at <= 0) entry.crowned_at = (long long)(i + 1);
        done &= migrate_record(champs_dir, entry.season_id, hall_of_fame_write_entry, &entry);
    }
    return done;
}

static int migrate_seasons(const char* root_dir, int is_wasm)
{
    char seasons_dir[PATH_MAX];
    if (join_path(seasons_dir, sizeof(seasons_dir), root_dir, "profile/seasons")) return 0;

    int done = 1;
    for (int slot = 0; slot < LEGACY_SEASON_SLOTS; slot++) {
        char src[PATH_MAX];
        int written = is_wasm ? snprintf(src, sizeof(src), "%s/season_%d.xml", root_dir, slot)
                              : snprintf(src, sizeof(src), "%s/saves/season_%d.xml", root_dir, slot);
        if (written < 0 || (size_t)written >= sizeof(src) || !path_exists(src)) continue;

        Season* s = season_load(src, NULL);
        if (!s) {
            pnb_log(LOG_WARN, "Migration: the Season in old slot %d cannot be read", slot + 1);
            continue;
        }
        if (s->updated_at <= 0) s->updated_at = (long long)(slot + 1);
        done &= migrate_record(seasons_dir, s->id, season_write_record, s);
        season_destroy(s);
    }
    return done;
}

static int find_club_by_id(const TeamCatalog* cat, const char* id)
{
    if (!cat || !cat->teams || !id) return -1;
    for (int i = 0; i < cat->count; i++) {
        if (cat->teams[i].id && strcmp(cat->teams[i].id, id) == 0) return i;
    }
    return -1;
}

static int migrate_clubs(const char* root_dir, const char* base_teams_xml)
{
    if (!base_teams_xml || base_teams_xml[0] == '\0') return 1;
    char legacy_dir[PATH_MAX], clubs_dir[PATH_MAX];
    if (join_path(legacy_dir, sizeof(legacy_dir), root_dir, "teams") || !has_legacy_teams(legacy_dir)) return 1;
    if (join_path(clubs_dir, sizeof(clubs_dir), root_dir, "profile/clubs")) return 0;

    TeamCatalog stock = {0};
    TeamCatalog legacy = {0};
    int done = fill_player_data(&stock, base_teams_xml) == 0 &&
               fill_player_data_with_user_dir(&legacy, base_teams_xml, legacy_dir) == 0;
    if (done) {
        // What the player changed or added, then a note for each stock club they removed.
        for (int i = 0; i < legacy.count; i++) {
            const TeamData* club = &legacy.teams[i];
            const int in_stock = find_club_by_id(&stock, club->id);
            if (in_stock >= 0 && team_data_equal(club, &stock.teams[in_stock])) continue;
            done &= migrate_record(clubs_dir, club->id, club_write_record, club);
        }
        for (int i = 0; i < stock.count; i++) {
            const char* id = stock.teams[i].id;
            if (find_club_by_id(&legacy, id) < 0) done &= migrate_record(clubs_dir, id, club_write_tombstone, id);
        }
    }
    clean_player_data(&legacy);
    clean_player_data(&stock);
    return done;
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

    int done = migrate_controls(root_dir);
    done &= migrate_champions(root_dir);
    done &= migrate_seasons(root_dir, is_wasm);
    done &= migrate_clubs(root_dir, base_teams_xml);
    if (!done) {
        pnb_log(LOG_WARN, "Migration: some of the old profile could not be written; it is tried again next time");
        return 1;
    }

    if (platform_ensure_dir(profile_dir) == 0) {
        char staged[PATH_MAX];
        if (platform_get_staging_path(staged, sizeof(staged), marker) == 0) {
            FILE* fp = fopen(staged, "wb");
            if (fp) {
                int bad = fputs("1\n", fp) == EOF;
                if (fclose(fp) == 0 && !bad) {
                    platform_commit_after_pending(marker, staged);
                } else {
                    remove(staged);
                }
            }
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
