#include "fill_player_data.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "session.h"
#include "team_data.h"
#include "tiny_xml.h"

#define REQUIRED_TEAM_COUNT 8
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

int clean_player_data(StateInfo* stateInfo)
{
    if (stateInfo == NULL) return 0;
    for (int i = 0; i < stateInfo->num_teams; i++) {
        free_team(&stateInfo->team_data[i]);
    }
    free(stateInfo->team_data);
    stateInfo->team_data = NULL;
    stateInfo->num_teams = 0;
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
    stateInfo->num_teams = 0;
    stateInfo->team_data = NULL;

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
    if (num_teams != REQUIRED_TEAM_COUNT) {
        printf("PNB requires exactly %d teams in %s (found %d)\n", REQUIRED_TEAM_COUNT, filename, num_teams);
        xml_free(root);
        return -1;
    }

    stateInfo->team_data = (TeamData*)calloc((size_t)num_teams, sizeof(TeamData));
    if (stateInfo->team_data == NULL) {
        printf("Failed to allocate memory for teams\n");
        xml_free(root);
        return -1;
    }
    stateInfo->num_teams = num_teams;

    int team_index = 0;
    for (const XmlNode* team_node = xml_find_child(root, "team"); team_node != NULL;
         team_node = xml_next_sibling(team_node, "team")) {
        const char* team_id = xml_attr(team_node, "id");
        const char* team_name = xml_child_text(team_node, "team_name");
        const XmlNode* players_node = xml_find_child(team_node, "players");
        if (team_id == NULL || team_id[0] == '\0' || team_name == NULL || team_name[0] == '\0' ||
            players_node == NULL) {
            printf("Failed to read team metadata in %s\n", filename);
            xml_free(root);
            clean_player_data(stateInfo);
            return -1;
        }

        TeamData* team = &stateInfo->team_data[team_index];
        team->id = dup_string(team_id);
        team->name = dup_string(team_name);
        if (team->id == NULL || team->name == NULL) {
            xml_free(root);
            clean_player_data(stateInfo);
            return -1;
        }

        int num_players = xml_count_children(players_node, "player");
        if (num_players < PLAYERS_IN_TEAM + JOKER_COUNT) {
            printf("Team %s has %d players (need at least %d)\n", team->id, num_players, PLAYERS_IN_TEAM + JOKER_COUNT);
            xml_free(root);
            clean_player_data(stateInfo);
            return -1;
        }

        team->players = (PlayerData*)calloc((size_t)num_players, sizeof(PlayerData));
        if (team->players == NULL) {
            printf("Failed to allocate memory for players in team: %s\n", team->id);
            xml_free(root);
            clean_player_data(stateInfo);
            return -1;
        }
        team->num_players = num_players;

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
                printf("Failed to read player data in team: %s\n", team->id);
                xml_free(root);
                clean_player_data(stateInfo);
                return -1;
            }

            team->players[player_index].id = dup_string(player_id);
            team->players[player_index].name = dup_string(player_name);
            if (team->players[player_index].id == NULL || team->players[player_index].name == NULL) {
                xml_free(root);
                clean_player_data(stateInfo);
                return -1;
            }
            team->players[player_index].speed = clamp_stat(speed);
            team->players[player_index].power = clamp_stat(power);
            player_index++;
        }

        team_index++;
    }

    xml_free(root);
    return 0;
}
