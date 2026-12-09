#include "fill_player_data.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kit_atlas.h"
#include "platform.h"
#include "session.h"
#include "team_data.h"
#include "tiny_xml.h"

#define PLAYER_STAT_MIN 1
#define PLAYER_STAT_MAX 5

static int clamp_stat(int value)
{
    if (value < PLAYER_STAT_MIN) return PLAYER_STAT_MIN;
    if (value > PLAYER_STAT_MAX) return PLAYER_STAT_MAX;
    return value;
}

static char* dup_string(const char* src)
{
    if (src == NULL) return NULL;
    size_t len = strlen(src);
    char* copy = (char*)malloc(len + 1);
    if (copy == NULL) return NULL;
    memcpy(copy, src, len + 1);
    return copy;
}

static int parse_stat_value(const char* raw, int* out_val)
{
    if (raw == NULL || raw[0] == '\0') return 0;
    char* end = NULL;
    errno = 0;
    long v = strtol(raw, &end, 10);
    if (errno == ERANGE || end == raw || *end != '\0' || v < INT_MIN || v > INT_MAX) return 0;
    *out_val = (int)v;
    return 1;
}

static void free_team(TeamData* team_data)
{
    if (team_data == NULL) return;
    for (int i = 0; i < team_data->num_players; i++) {
        free(team_data->players[i].id);
        free(team_data->players[i].name);
    }
    free(team_data->players);
    free(team_data->id);
    free(team_data->name);
    memset(team_data, 0, sizeof(*team_data));
}

static void free_team_array(TeamData* teams, int count)
{
    if (teams == NULL) return;
    for (int i = 0; i < count; i++) {
        free_team(&teams[i]);
    }
    free(teams);
}

int clean_player_data(StateInfo* stateInfo)
{
    if (stateInfo == NULL) return 0;
    free_team_array(stateInfo->team_data, stateInfo->num_teams);
    stateInfo->team_data = NULL;
    stateInfo->num_teams = 0;
    return 0;
}

static TeamKit parse_team_kit(const XmlNode* team_node, int fallback_index)
{
    TeamKit kit = kit_default_for_index(fallback_index);
    const XmlNode* kit_node = xml_find_child(team_node, "kit");
    if (kit_node == NULL) {
        return kit;
    }

    KitColor col;
    if (kit_parse_hex_color(xml_attr(kit_node, "jersey"), &col)) kit.jersey = col;
    if (kit_parse_hex_color(xml_attr(kit_node, "stripe"), &col)) kit.jersey_stripe = col;
    if (kit_parse_hex_color(xml_attr(kit_node, "sleeves"), &col)) kit.sleeves = col;
    if (kit_parse_hex_color(xml_attr(kit_node, "pants"), &col)) kit.pants = col;
    if (kit_parse_hex_color(xml_attr(kit_node, "pants_panel"), &col)) kit.pants_panel = col;
    if (kit_parse_hex_color(xml_attr(kit_node, "helmet"), &col)) kit.helmet = col;
    if (kit_parse_hex_color(xml_attr(kit_node, "collar"), &col)) kit.collar = col;

    const char* pat = xml_attr(kit_node, "pattern");
    if (pat != NULL) {
        kit.pattern = kit_parse_pattern(pat);
    }
    const char* pp = xml_attr(kit_node, "pants_pinstripe");
    if (pp != NULL) {
        kit.pants_pinstripe = (strcmp(pp, "1") == 0 || strcmp(pp, "true") == 0) ? 1 : 0;
    }
    return kit;
}

static int parse_team_node(const XmlNode* team_node, int fallback_index, int is_custom, TeamData* out_team)
{
    memset(out_team, 0, sizeof(*out_team));
    const char* team_id = xml_attr(team_node, "id");
    const char* team_name = xml_child_text(team_node, "team_name");
    const XmlNode* players_node = xml_find_child(team_node, "players");
    if (team_id == NULL || team_id[0] == '\0' || team_name == NULL || team_name[0] == '\0' || players_node == NULL) {
        return -1;
    }

    int num_players = xml_count_children(players_node, "player");
    if (num_players < PLAYERS_IN_TEAM + JOKER_COUNT) {
        return -1;
    }

    out_team->id = dup_string(team_id);
    out_team->name = dup_string(team_name);
    out_team->kit = parse_team_kit(team_node, fallback_index);
    out_team->is_custom = is_custom;
    out_team->players = (PlayerData*)calloc((size_t)num_players, sizeof(PlayerData));
    if (out_team->id == NULL || out_team->name == NULL || out_team->players == NULL) {
        free_team(out_team);
        return -1;
    }
    out_team->num_players = num_players;

    int player_index = 0;
    for (const XmlNode* player_node = xml_find_child(players_node, "player"); player_node != NULL;
         player_node = xml_next_sibling(player_node, "player")) {
        const char* player_id = xml_attr(player_node, "id");
        const char* player_name = xml_child_text(player_node, "name");
        const char* speed_str = xml_child_text(player_node, "speed");
        const char* power_str = xml_child_text(player_node, "power");

        int speed = 0;
        int power = 0;
        if (player_id == NULL || player_id[0] == '\0' || player_name == NULL || player_name[0] == '\0' ||
            !parse_stat_value(speed_str, &speed) || !parse_stat_value(power_str, &power)) {
            free_team(out_team);
            return -1;
        }

        out_team->players[player_index].id = dup_string(player_id);
        out_team->players[player_index].name = dup_string(player_name);
        if (out_team->players[player_index].id == NULL || out_team->players[player_index].name == NULL) {
            free_team(out_team);
            return -1;
        }
        out_team->players[player_index].speed = clamp_stat(speed);
        out_team->players[player_index].power = clamp_stat(power);
        player_index++;
    }
    return 0;
}

static int find_team_by_id(const TeamData* teams, int count, const char* id)
{
    if (!teams || !id) return -1;
    for (int i = 0; i < count; i++) {
        if (teams[i].id && strcmp(teams[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

static int load_teams_from_xml(const char* filename, int is_custom, TeamData** out_teams, int* out_count)
{
    *out_teams = NULL;
    *out_count = 0;

    XmlNode* root = xml_parse_file(filename);
    if (root == NULL) {
        printf("Failed to load XML file: %s\n", filename);
        return -1;
    }

    if (strcmp(root->tag, "teams") != 0) {
        printf("No 'teams' root element found in XML file: %s\n", filename);
        xml_free(root);
        return -1;
    }

    int num_teams = xml_count_children(root, "team");
    if (num_teams < 1 || num_teams > MAX_LOADED_TEAMS) {
        printf("PNB requires 1..%d teams in %s (found %d)\n", MAX_LOADED_TEAMS, filename, num_teams);
        xml_free(root);
        return -1;
    }

    TeamData* teams = (TeamData*)calloc((size_t)num_teams, sizeof(TeamData));
    if (teams == NULL) {
        xml_free(root);
        return -1;
    }

    int loaded = 0;
    for (const XmlNode* team_node = xml_find_child(root, "team"); team_node != NULL;
         team_node = xml_next_sibling(team_node, "team")) {
        if (parse_team_node(team_node, loaded, is_custom, &teams[loaded]) != 0) {
            printf("Failed to read team data in %s\n", filename);
            free_team_array(teams, loaded);
            xml_free(root);
            return -1;
        }
        if (find_team_by_id(teams, loaded, teams[loaded].id) >= 0) {
            printf("Duplicate team id '%s' in %s\n", teams[loaded].id, filename);
            free_team_array(teams, loaded + 1);
            xml_free(root);
            return -1;
        }
        loaded++;
    }

    xml_free(root);
    *out_teams = teams;
    *out_count = loaded;
    return 0;
}

int fill_player_data(StateInfo* stateInfo, const char* filename)
{
    if (stateInfo == NULL || filename == NULL) {
        return -1;
    }
    if (stateInfo->team_data != NULL) {
        clean_player_data(stateInfo);
    }

    TeamData* teams = NULL;
    int count = 0;
    if (load_teams_from_xml(filename, 0, &teams, &count) != 0) {
        return -1;
    }
    stateInfo->team_data = teams;
    stateInfo->num_teams = count;
    return 0;
}

static void catalog_remove_id(TeamData* catalog, int* count, const char* id)
{
    int idx = find_team_by_id(catalog, *count, id);
    if (idx < 0) return;
    free_team(&catalog[idx]);
    for (int i = idx; i + 1 < *count; i++) {
        catalog[i] = catalog[i + 1];
    }
    (*count)--;
    memset(&catalog[*count], 0, sizeof(TeamData));
}

static void catalog_upsert(TeamData* catalog, int* count, TeamData* incoming)
{
    int existing = find_team_by_id(catalog, *count, incoming->id);
    if (existing >= 0) {
        free_team(&catalog[existing]);
        catalog[existing] = *incoming;
        memset(incoming, 0, sizeof(*incoming));
    } else if (*count < MAX_LOADED_TEAMS) {
        catalog[*count] = *incoming;
        (*count)++;
        memset(incoming, 0, sizeof(*incoming));
    } else {
        free_team(incoming);
    }
}

static void apply_merge_document(const XmlNode* root, TeamData* catalog, int* count)
{
    if (strcmp(root->tag, "team") == 0) {
        TeamData parsed;
        if (parse_team_node(root, *count, 1, &parsed) == 0) {
            catalog_upsert(catalog, count, &parsed);
        }
        return;
    }
    if (strcmp(root->tag, "teams") != 0) {
        return;
    }

    for (const XmlNode* rem = xml_find_child(root, "remove"); rem != NULL; rem = xml_next_sibling(rem, "remove")) {
        const char* id = xml_attr(rem, "id");
        if (id != NULL && id[0] != '\0') {
            catalog_remove_id(catalog, count, id);
        }
    }
    for (const XmlNode* team_node = xml_find_child(root, "team"); team_node != NULL;
         team_node = xml_next_sibling(team_node, "team")) {
        TeamData parsed;
        if (parse_team_node(team_node, *count, 1, &parsed) == 0) {
            catalog_upsert(catalog, count, &parsed);
        }
    }
}

int fill_player_data_with_user_dir(StateInfo* stateInfo, const char* base_filename, const char* user_teams_dir)
{
    if (fill_player_data(stateInfo, base_filename) != 0) {
        return -1;
    }
    if (user_teams_dir == NULL || user_teams_dir[0] == '\0') {
        return 0;
    }

    TeamData* catalog = (TeamData*)calloc(MAX_LOADED_TEAMS, sizeof(TeamData));
    if (catalog == NULL) return 0;

    int count = stateInfo->num_teams;
    if (count > MAX_LOADED_TEAMS) count = MAX_LOADED_TEAMS;
    memcpy(catalog, stateInfo->team_data, sizeof(TeamData) * (size_t)count);
    free(stateInfo->team_data);
    stateInfo->team_data = NULL;
    stateInfo->num_teams = 0;

    // 1. Check `<user_teams_dir>/teams.xml` (replace by default, or merge if mode="merge").
    char override_path[PATH_MAX];
    int path_n = snprintf(override_path, sizeof(override_path), "%s/teams.xml", user_teams_dir);
    if (path_n > 0 && (size_t)path_n < sizeof(override_path)) {
        FILE* probe = fopen(override_path, "rb");
        if (probe != NULL) {
            fclose(probe);
            XmlNode* root = xml_parse_file(override_path);
            if (root != NULL && strcmp(root->tag, "teams") == 0) {
                const char* mode = xml_attr(root, "mode");
                if (mode != NULL && strcmp(mode, "merge") == 0) {
                    apply_merge_document(root, catalog, &count);
                } else {
                    TeamData* replaced = NULL;
                    int replaced_count = 0;
                    if (load_teams_from_xml(override_path, 1, &replaced, &replaced_count) == 0 && replaced_count >= 1) {
                        for (int i = 0; i < count; i++)
                            free_team(&catalog[i]);
                        memset(catalog, 0, sizeof(TeamData) * MAX_LOADED_TEAMS);
                        memcpy(catalog, replaced, sizeof(TeamData) * (size_t)replaced_count);
                        free(replaced);
                        count = replaced_count;
                    }
                }
            }
            xml_free(root);
        }
    }

    // 2. Apply any drop-in `<user_teams_dir>/*.xml` club files in deterministic alphabetical order.
    char (*extra_files)[256] = (char (*)[256])calloc(MAX_LOADED_TEAMS, sizeof(*extra_files));
    if (extra_files != NULL) {
        int extra_count = platform_list_xml_files(user_teams_dir, extra_files, MAX_LOADED_TEAMS);
        for (int i = 0; i < extra_count; i++) {
            char file_path[PATH_MAX];
            int fn = snprintf(file_path, sizeof(file_path), "%s/%s", user_teams_dir, extra_files[i]);
            if (fn <= 0 || (size_t)fn >= sizeof(file_path)) continue;
            XmlNode* root = xml_parse_file(file_path);
            if (root != NULL) {
                apply_merge_document(root, catalog, &count);
                xml_free(root);
            }
        }
        free(extra_files);
    }

    // Fail-safe: if user removals emptied the entire catalog, fall back to shipped defaults.
    if (count < 1) {
        free(catalog);
        return fill_player_data(stateInfo, base_filename);
    }

    TeamData* final_teams = (TeamData*)calloc((size_t)count, sizeof(TeamData));
    if (final_teams == NULL) {
        free_team_array(catalog, count);
        return fill_player_data(stateInfo, base_filename);
    }
    memcpy(final_teams, catalog, sizeof(TeamData) * (size_t)count);
    free(catalog);
    stateInfo->team_data = final_teams;
    stateInfo->num_teams = count;
    return 0;
}
