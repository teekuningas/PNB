#include "hall_of_fame.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tiny_xml.h"
#include "version.h"

#define HALL_SAVE_SCHEMA 1

static void copy_text(char* out, const char* text)
{
    snprintf(out, HALL_OF_FAME_TEXT, "%s", (text != NULL) ? text : "");
}

// The row a finished season earns, or 0 when it has no champions yet.
static int entry_from_season(const Season* season, HallOfFameEntry* out)
{
    if (season == NULL || season->phase != SEASON_PHASE_FINISHED) return 0;
    if (season->gold_club < 0 || season->gold_club >= season->num_clubs) return 0;
    const TeamData* champions = &season->clubs[season->gold_club];

    memset(out, 0, sizeof(*out));
    out->season_id = season->id;
    copy_text(out->club_id, champions->id);
    copy_text(out->club_name, champions->name);
    if (season->silver_club >= 0 && season->silver_club < season->num_clubs) {
        copy_text(out->runner_up_name, season->clubs[season->silver_club].name);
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
        copy_text(out->best_player, champions->players[best].name);
        out->best_kunnarit = stat->kunnarit;
        out->best_lyodyt = stat->lyodyt;
        out->best_tuodut = stat->tuodut;
    }
    return 1;
}

int hall_of_fame_record(HallOfFame* hall, const Season* season)
{
    HallOfFameEntry entry;
    if (hall == NULL || !entry_from_season(season, &entry)) return 0;

    for (int i = 0; i < hall->count; i++) {
        if (hall->entries[i].season_id != entry.season_id) continue;
        if (memcmp(&hall->entries[i], &entry, sizeof(entry)) == 0) return 0;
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
        HallOfFameEntry* e = &hall->entries[hall->count];
        memset(e, 0, sizeof(*e));
        const char* season_id = xml_attr(n, "season");
        e->season_id = (season_id != NULL) ? (unsigned int)strtoul(season_id, NULL, 10) : 0u;
        copy_text(e->club_id, xml_attr(n, "club_id"));
        copy_text(e->club_name, xml_attr(n, "club"));
        copy_text(e->runner_up_name, xml_attr(n, "runner_up"));
        e->final_wins = xml_attr_int(n, "won", 0);
        e->final_losses = xml_attr_int(n, "lost", 0);
        e->user_club = xml_attr_int(n, "user", 0) ? 1 : 0;
        copy_text(e->best_player, xml_attr(n, "best"));
        e->best_kunnarit = xml_attr_int(n, "k", 0);
        e->best_lyodyt = xml_attr_int(n, "l", 0);
        e->best_tuodut = xml_attr_int(n, "t", 0);
        if (e->club_name[0] != '\0') hall->count++;
    }
    xml_free(root);
    return 0;
}

static void write_attr(FILE* fp, const char* name, const char* value)
{
    fprintf(fp, " %s=\"", name);
    xml_write_escaped(fp, value);
    fputc('"', fp);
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
        const HallOfFameEntry* e = &hall->entries[i];
        fprintf(fp, "  <champions season=\"%u\"", e->season_id);
        write_attr(fp, "club_id", e->club_id);
        write_attr(fp, "club", e->club_name);
        write_attr(fp, "runner_up", e->runner_up_name);
        fprintf(fp, " won=\"%d\" lost=\"%d\" user=\"%d\"", e->final_wins, e->final_losses, e->user_club);
        write_attr(fp, "best", e->best_player);
        fprintf(fp, " k=\"%d\" l=\"%d\" t=\"%d\" />\n", e->best_kunnarit, e->best_lyodyt, e->best_tuodut);
    }
    fprintf(fp, "</hall_of_fame>\n");
    return (fclose(fp) == 0) ? 0 : -1;
}
