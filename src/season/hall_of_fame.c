#include "hall_of_fame.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "tiny_xml.h"
#include "version.h"

#define HALL_SAVE_SCHEMA 1

static void copy_text(char* out, size_t size, const char* text)
{
    snprintf(out, size, "%s", (text != NULL) ? text : "");
}

int hall_of_fame_entry_from_season(const Season* season, HallOfFameEntry* out)
{
    if (season == NULL || out == NULL || season->phase != SEASON_PHASE_FINISHED) return 0;
    if (season->gold_club < 0 || season->gold_club >= season->num_clubs) return 0;
    if (season->id[0] == '\0') return 0;
    const TeamData* champions = &season->clubs[season->gold_club];

    memset(out, 0, sizeof(*out));
    copy_text(out->season_id, sizeof(out->season_id), season->id);
    out->crowned_at = season->updated_at > 0 ? season->updated_at : (long long)time(NULL);
    copy_text(out->club_id, sizeof(out->club_id), champions->id);
    copy_text(out->club_name, sizeof(out->club_name), champions->name);
    if (season->silver_club >= 0 && season->silver_club < season->num_clubs) {
        copy_text(out->runner_up_name, sizeof(out->runner_up_name), season->clubs[season->silver_club].name);
    }
    const PlayoffSeries* final = &season->series[SEASON_SERIES_FINAL];
    if (final->active) {
        const int champions_are_a = (final->club_a == season->gold_club);
        out->final_wins = champions_are_a ? final->wins_a : final->wins_b;
        out->final_losses = champions_are_a ? final->wins_b : final->wins_a;
    }
    out->user_club = (season->gold_club == season->user_club) ? 1 : 0;

    const int best = season_best_player(season, season->gold_club);
    if (best >= 0 && best < champions->num_players) {
        const SeasonPlayerStat* stat = &season->stats[season->gold_club][best];
        copy_text(out->best_player, sizeof(out->best_player), champions->players[best].name);
        out->best_kunnarit = stat->kunnarit;
        out->best_lyodyt = stat->lyodyt;
        out->best_tuodut = stat->tuodut;
    }
    return 1;
}

static int entries_same_result(const HallOfFameEntry* a, const HallOfFameEntry* b)
{
    return strcmp(a->season_id, b->season_id) == 0 && strcmp(a->club_id, b->club_id) == 0 &&
           strcmp(a->club_name, b->club_name) == 0 && strcmp(a->runner_up_name, b->runner_up_name) == 0 &&
           a->final_wins == b->final_wins && a->final_losses == b->final_losses && a->user_club == b->user_club &&
           strcmp(a->best_player, b->best_player) == 0 && a->best_kunnarit == b->best_kunnarit &&
           a->best_lyodyt == b->best_lyodyt && a->best_tuodut == b->best_tuodut;
}

int hall_of_fame_record(HallOfFame* hall, const Season* season)
{
    HallOfFameEntry entry;
    if (hall == NULL || !hall_of_fame_entry_from_season(season, &entry)) return 0;

    for (int i = 0; i < hall->count; i++) {
        if (strcmp(hall->entries[i].season_id, entry.season_id) != 0) continue;
        if (entries_same_result(&hall->entries[i], &entry)) return 0;
        hall->entries[i] = entry;
        return 1;
    }
    if (hall->count == HALL_OF_FAME_MAX) {
        memmove(&hall->entries[0], &hall->entries[1], sizeof(HallOfFameEntry) * (HALL_OF_FAME_MAX - 1));
        hall->count--;
    }
    hall->entries[hall->count++] = entry;
    return 1;
}

int hall_of_fame_titles(const HallOfFame* hall, const char* club_id)
{
    if (hall == NULL || club_id == NULL || club_id[0] == '\0') return 0;
    int titles = 0;
    for (int i = 0; i < hall->count; i++) {
        if (strcmp(hall->entries[i].club_id, club_id) == 0) titles++;
    }
    return titles;
}

static int parse_entry_attrs(const XmlNode* n, HallOfFameEntry* e)
{
    memset(e, 0, sizeof(*e));
    const char* season_id = xml_attr(n, "season");
    copy_text(e->season_id, sizeof(e->season_id), season_id);
    const char* crowned = xml_attr(n, "crowned_at");
    if (crowned != NULL && crowned[0] != '\0') e->crowned_at = strtoll(crowned, NULL, 10);
    copy_text(e->club_id, sizeof(e->club_id), xml_attr(n, "club_id"));
    copy_text(e->club_name, sizeof(e->club_name), xml_attr(n, "club"));
    copy_text(e->runner_up_name, sizeof(e->runner_up_name), xml_attr(n, "runner_up"));
    e->final_wins = xml_attr_int(n, "won", 0);
    e->final_losses = xml_attr_int(n, "lost", 0);
    e->user_club = xml_attr_int(n, "user", 0) ? 1 : 0;
    copy_text(e->best_player, sizeof(e->best_player), xml_attr(n, "best"));
    e->best_kunnarit = xml_attr_int(n, "k", 0);
    e->best_lyodyt = xml_attr_int(n, "l", 0);
    e->best_tuodut = xml_attr_int(n, "t", 0);
    return (e->club_name[0] != '\0' && e->season_id[0] != '\0') ? 0 : -1;
}

static void write_attr(FILE* fp, const char* name, const char* value)
{
    fprintf(fp, " %s=\"", name);
    xml_write_escaped(fp, value);
    fputc('"', fp);
}

static void write_entry_attrs(FILE* fp, const HallOfFameEntry* e)
{
    write_attr(fp, "season", e->season_id);
    fprintf(fp, " crowned_at=\"%lld\"", e->crowned_at);
    write_attr(fp, "club_id", e->club_id);
    write_attr(fp, "club", e->club_name);
    write_attr(fp, "runner_up", e->runner_up_name);
    fprintf(fp, " won=\"%d\" lost=\"%d\" user=\"%d\"", e->final_wins, e->final_losses, e->user_club);
    write_attr(fp, "best", e->best_player);
    fprintf(fp, " k=\"%d\" l=\"%d\" t=\"%d\"", e->best_kunnarit, e->best_lyodyt, e->best_tuodut);
}

static int compare_entries_oldest_first(const HallOfFameEntry* a, const HallOfFameEntry* b)
{
    if (a->crowned_at != b->crowned_at) return (a->crowned_at < b->crowned_at) ? -1 : 1;
    return strcmp(a->season_id, b->season_id);
}

int hall_of_fame_load_dir(HallOfFame* hall, const char* dir_path)
{
    if (hall == NULL) return -1;
    memset(hall, 0, sizeof(*hall));
    if (dir_path == NULL || dir_path[0] == '\0') return 0;

    enum { MAX_CHAMPION_FILES = 256 };
    char (*files)[256] = (char (*)[256])calloc(MAX_CHAMPION_FILES, sizeof(*files));
    if (!files) return -1;

    int file_count = platform_list_dir_xml_files(dir_path, files, MAX_CHAMPION_FILES);
    int failed = 0;

    HallOfFameEntry* loaded =
        file_count > 0 ? (HallOfFameEntry*)calloc((size_t)file_count, sizeof(HallOfFameEntry)) : NULL;
    int loaded_count = 0;

    for (int i = 0; i < file_count; i++) {
        char path[PATH_MAX];
        int n = snprintf(path, sizeof(path), "%s/%s", dir_path, files[i]);
        if (n <= 0 || (size_t)n >= sizeof(path)) {
            failed = 1;
            continue;
        }
        XmlNode* root = xml_parse_file(path);
        if (root == NULL || strcmp(root->tag, "champion") != 0 ||
            xml_attr_int(root, "version", 0) != HALL_SAVE_SCHEMA) {
            xml_free(root);
            failed = 1;
            continue;
        }
        HallOfFameEntry e;
        if (parse_entry_attrs(root, &e) == 0 && loaded != NULL) {
            if (e.crowned_at <= 0) e.crowned_at = platform_file_mtime(path);
            loaded[loaded_count++] = e;
        } else {
            failed = 1;
        }
        xml_free(root);
    }

    // Sort oldest first by (crowned_at, season_id), then keep the HALL_OF_FAME_MAX newest.
    for (int i = 1; i < loaded_count; i++) {
        HallOfFameEntry key = loaded[i];
        int j = i - 1;
        while (j >= 0 && compare_entries_oldest_first(&loaded[j], &key) > 0) {
            loaded[j + 1] = loaded[j];
            j--;
        }
        loaded[j + 1] = key;
    }
    int start = (loaded_count > HALL_OF_FAME_MAX) ? (loaded_count - HALL_OF_FAME_MAX) : 0;
    for (int i = start; i < loaded_count; i++) {
        hall->entries[hall->count++] = loaded[i];
    }

    free(loaded);
    free(files);
    return (failed && hall->count == 0) ? -1 : 0;
}

FileWriteStatus hall_of_fame_save_entry_to_dir(const HallOfFameEntry* entry, const char* dir_path)
{
    if (entry == NULL || entry->season_id[0] == '\0' || dir_path == NULL || dir_path[0] == '\0') return WRITE_FAILED;
    if (platform_ensure_dir(dir_path) != 0) return WRITE_FAILED;

    char path[PATH_MAX], staged[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s.xml", dir_path, entry->season_id);
    if (n <= 0 || (size_t)n >= sizeof(path)) return WRITE_FAILED;
    if (platform_get_staging_path(staged, sizeof(staged), path) != 0) return WRITE_FAILED;

    FILE* fp = fopen(staged, "w");
    if (!fp) return WRITE_FAILED;
    fprintf(
        fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<champion version=\"%d\" game_version=\"%s\"",
        HALL_SAVE_SCHEMA, PNB_VERSION
    );
    write_entry_attrs(fp, entry);
    fprintf(fp, " />\n");
    int bad = ferror(fp);
    if (fclose(fp) != 0 || bad) {
        remove(staged);
        return WRITE_FAILED;
    }
    return platform_commit_file(path, staged);
}

int hall_of_fame_load(HallOfFame* hall, const char* path)
{
    if (hall == NULL) return -1;
    memset(hall, 0, sizeof(*hall));
    if (path == NULL || path[0] == '\0') return 0;
    FILE* probe = fopen(path, "rb");
    if (probe == NULL) return errno == ENOENT ? 0 : -1;
    fclose(probe);

    XmlNode* root = xml_parse_file(path);
    if (root == NULL || strcmp(root->tag, "hall_of_fame") != 0 ||
        xml_attr_int(root, "version", 0) != HALL_SAVE_SCHEMA) {
        xml_free(root);
        return -1;
    }
    for (const XmlNode* n = xml_find_child(root, "champions"); n != NULL && hall->count < HALL_OF_FAME_MAX;
         n = xml_next_sibling(n, "champions")) {
        HallOfFameEntry e;
        if (parse_entry_attrs(n, &e) == 0) {
            hall->entries[hall->count++] = e;
        }
    }
    xml_free(root);
    return 0;
}

int hall_of_fame_save(const HallOfFame* hall, const char* path)
{
    if (hall == NULL || path == NULL || path[0] == '\0') return -1;
    FILE* fp = fopen(path, "w");
    if (fp == NULL) return -1;
    fprintf(
        fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<hall_of_fame version=\"%d\" game_version=\"%s\">\n",
        HALL_SAVE_SCHEMA, PNB_VERSION
    );
    for (int i = 0; i < hall->count; i++) {
        fprintf(fp, "  <champions");
        write_entry_attrs(fp, &hall->entries[i]);
        fprintf(fp, " />\n");
    }
    fprintf(fp, "</hall_of_fame>\n");
    return (fclose(fp) == 0) ? 0 : -1;
}
