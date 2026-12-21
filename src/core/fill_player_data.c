#include "fill_player_data.h"
#include "foundation.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kit_atlas.h"
#include "platform.h"
#include "team_data.h"
#include "tiny_xml.h"
#include "version.h"

#define CLUB_SAVE_SCHEMA 1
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

void team_data_free_single(TeamData* team_data)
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
        team_data_free_single(&teams[i]);
    }
    free(teams);
}

int clean_player_data(TeamCatalog* cat)
{
    if (cat == NULL) return 0;
    free_team_array(cat->teams, cat->count);
    cat->teams = NULL;
    cat->count = 0;
    return 0;
}

static int parse_kit(const XmlNode* node, TeamKit* kit)
{
    if (!node || !kit_parse_hex_color(xml_attr(node, "jersey"), &kit->jersey) ||
        !kit_parse_hex_color(xml_attr(node, "stripe"), &kit->jersey_stripe) ||
        !kit_parse_hex_color(xml_attr(node, "sleeves"), &kit->sleeves) ||
        !kit_parse_hex_color(xml_attr(node, "pants"), &kit->pants) ||
        !kit_parse_hex_color(xml_attr(node, "pants_panel"), &kit->pants_panel) ||
        !kit_parse_hex_color(xml_attr(node, "helmet"), &kit->helmet) ||
        !kit_parse_hex_color(xml_attr(node, "collar"), &kit->collar))
        return -1;

    kit->pattern = kit_parse_pattern(xml_attr(node, "pattern"));
    const char* pins = xml_attr(node, "pants_pinstripe");
    kit->pants_pinstripe = pins && (strcmp(pins, "1") == 0 || strcmp(pins, "true") == 0);
    return 0;
}

int team_data_parse_xml_node(const XmlNode* team_node, int is_custom, TeamData* out_team)
{
    if (!team_node || !out_team) return -1;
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

    if (parse_kit(xml_find_child(team_node, "kit"), &out_team->kit) != 0 ||
        parse_kit(xml_find_child(team_node, "alternate_kit"), &out_team->alternate_kit) != 0) {
        fprintf(stderr, "Club '%s' needs valid colors in <kit> and <alternate_kit>.\n", team_id);
        return -1;
    }
    out_team->id = dup_string(team_id);
    out_team->name = dup_string(team_name);
    out_team->is_custom = is_custom;
    out_team->players = (PlayerData*)calloc((size_t)num_players, sizeof(PlayerData));
    if (out_team->id == NULL || out_team->name == NULL || out_team->players == NULL) {
        team_data_free_single(out_team);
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
            team_data_free_single(out_team);
            return -1;
        }

        out_team->players[player_index].id = dup_string(player_id);
        out_team->players[player_index].name = dup_string(player_name);
        if (out_team->players[player_index].id == NULL || out_team->players[player_index].name == NULL) {
            team_data_free_single(out_team);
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
        if (team_data_parse_xml_node(team_node, is_custom, &teams[loaded]) != 0) {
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

int fill_player_data(TeamCatalog* cat, const char* filename)
{
    if (cat == NULL || filename == NULL) {
        return -1;
    }
    if (cat->teams != NULL) {
        clean_player_data(cat);
    }

    TeamData* teams = NULL;
    int count = 0;
    if (load_teams_from_xml(filename, 0, &teams, &count) != 0) {
        return -1;
    }
    cat->teams = teams;
    cat->count = count;
    return 0;
}

static void catalog_remove_id(TeamData* catalog, int* count, const char* id)
{
    int idx = find_team_by_id(catalog, *count, id);
    if (idx < 0) return;
    team_data_free_single(&catalog[idx]);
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
        team_data_free_single(&catalog[existing]);
        catalog[existing] = *incoming;
        memset(incoming, 0, sizeof(*incoming));
    } else if (*count < MAX_LOADED_TEAMS) {
        catalog[*count] = *incoming;
        (*count)++;
        memset(incoming, 0, sizeof(*incoming));
    } else {
        team_data_free_single(incoming);
    }
}

// One club from a file of its own, ours or a friend's. The club is kept under its id from here on, so an id that could
// not name its file is refused with the rest of the file.
static int parse_single_club_root(const XmlNode* root, TeamData* out_team)
{
    if (!root || !out_team) return -1;
    const XmlNode* team = NULL;
    if (strcmp(root->tag, "club") == 0) {
        if (xml_attr_int(root, "version", 0) == CLUB_SAVE_SCHEMA) team = xml_find_child(root, "team");
    } else if (strcmp(root->tag, "team") == 0) {
        team = root;
    }
    if (team == NULL || !platform_record_id_is_valid(xml_attr(team, "id"))) return -1;
    return team_data_parse_xml_node(team, 1, out_team);
}

static void apply_merge_document(const XmlNode* root, TeamData* catalog, int* count)
{
    if (strcmp(root->tag, "club_removed") == 0) {
        int ver = xml_attr_int(root, "version", CLUB_SAVE_SCHEMA);
        if (ver != CLUB_SAVE_SCHEMA) return;
        const char* id = xml_attr(root, "id");
        if (id != NULL && id[0] != '\0') catalog_remove_id(catalog, count, id);
        return;
    }
    if (strcmp(root->tag, "club") == 0 || strcmp(root->tag, "team") == 0) {
        TeamData parsed;
        if (parse_single_club_root(root, &parsed) == 0) catalog_upsert(catalog, count, &parsed);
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
        if (team_data_parse_xml_node(team_node, 1, &parsed) == 0) {
            catalog_upsert(catalog, count, &parsed);
        }
    }
}

static int load_catalog_imports(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir)
{
    if (fill_player_data(cat, base_filename) != 0) {
        return -1;
    }
    if (user_teams_dir == NULL || user_teams_dir[0] == '\0') {
        return 0;
    }

    TeamData* catalog = (TeamData*)calloc(MAX_LOADED_TEAMS, sizeof(TeamData));
    if (catalog == NULL) return 0;

    int count = cat->count;
    if (count > MAX_LOADED_TEAMS) count = MAX_LOADED_TEAMS;
    memcpy(catalog, cat->teams, sizeof(TeamData) * (size_t)count);
    free(cat->teams);
    cat->teams = NULL;
    cat->count = 0;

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
                            team_data_free_single(&catalog[i]);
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
        return fill_player_data(cat, base_filename);
    }

    TeamData* final_teams = (TeamData*)calloc((size_t)count, sizeof(TeamData));
    if (final_teams == NULL) {
        free_team_array(catalog, count);
        return fill_player_data(cat, base_filename);
    }
    memcpy(final_teams, catalog, sizeof(TeamData) * (size_t)count);
    free(catalog);
    cat->teams = final_teams;
    cat->count = count;
    return 0;
}

int fill_player_data_from_profile(TeamCatalog* cat, const char* base_filename, const char* profile_clubs_dir)
{
    if (!cat || !base_filename) return -1;
    if (fill_player_data(cat, base_filename) != 0) return -1;
    if (profile_clubs_dir == NULL || profile_clubs_dir[0] == '\0') return 0;

    TeamData* catalog = (TeamData*)calloc(MAX_LOADED_TEAMS, sizeof(TeamData));
    if (catalog == NULL) return 0;

    int count = cat->count;
    if (count > MAX_LOADED_TEAMS) count = MAX_LOADED_TEAMS;
    memcpy(catalog, cat->teams, sizeof(TeamData) * (size_t)count);
    free(cat->teams);
    cat->teams = NULL;
    cat->count = 0;

    char (*files)[256] = (char (*)[256])calloc(MAX_LOADED_TEAMS * 2, sizeof(*files));
    if (files != NULL) {
        int file_count = platform_list_dir_xml_files(profile_clubs_dir, files, MAX_LOADED_TEAMS * 2);
        for (int i = 0; i < file_count; i++) {
            char file_path[PATH_MAX];
            int fn = snprintf(file_path, sizeof(file_path), "%s/%s", profile_clubs_dir, files[i]);
            if (fn <= 0 || (size_t)fn >= sizeof(file_path)) continue;
            XmlNode* root = xml_parse_file(file_path);
            if (root != NULL) {
                apply_merge_document(root, catalog, &count);
                xml_free(root);
            }
        }
        free(files);
    }

    if (count < 2) {
        free_team_array(catalog, count);
        return fill_player_data(cat, base_filename);
    }

    TeamData* final_teams = (TeamData*)calloc((size_t)count, sizeof(TeamData));
    if (final_teams == NULL) {
        free_team_array(catalog, count);
        return fill_player_data(cat, base_filename);
    }
    memcpy(final_teams, catalog, sizeof(TeamData) * (size_t)count);
    free(catalog);
    cat->teams = final_teams;
    cat->count = count;
    return 0;
}

int team_catalog_editor_path(char* path, size_t size, const char* user_teams_dir)
{
    if (!user_teams_dir || !user_teams_dir[0]) return 1;
    int n = snprintf(path, size, "%s/.editor.xml", user_teams_dir);
    return n <= 0 || (size_t)n >= size;
}

int fill_player_data_with_user_dir(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir)
{
    if (!cat) return -1;
    char path[PATH_MAX];
    if (!team_catalog_editor_path(path, sizeof(path), user_teams_dir)) {
        FILE* probe = fopen(path, "rb");
        if (probe) {
            fclose(probe);
            TeamCatalog saved = {0};
            if (load_teams_from_xml(path, 1, &saved.teams, &saved.count) == 0) {
                clean_player_data(cat);
                *cat = saved;
                return 0;
            }
        } else if (errno != ENOENT) {
            fprintf(stderr, "Could not read the edited club catalog: %s\n", strerror(errno));
        }
    }
    return load_catalog_imports(cat, base_filename, user_teams_dir);
}

static void write_indent(FILE* fp, int spaces)
{
    for (int i = 0; i < spaces; i++) {
        fputc(' ', fp);
    }
}

int team_data_clone(const TeamData* src, TeamData* dst)
{
    if (!src || !dst || src->num_players < PLAYERS_IN_TEAM + JOKER_COUNT || !src->players) return -1;
    memset(dst, 0, sizeof(*dst));
    dst->id = dup_string(src->id ? src->id : "t0");
    dst->name = dup_string(src->name ? src->name : "Club");
    dst->kit = src->kit;
    dst->alternate_kit = src->alternate_kit;
    dst->is_custom = src->is_custom;
    dst->players = (PlayerData*)calloc((size_t)src->num_players, sizeof(PlayerData));
    if (!dst->id || !dst->name || !dst->players) {
        team_data_free_single(dst);
        return -1;
    }
    dst->num_players = src->num_players;
    for (int i = 0; i < src->num_players; i++) {
        dst->players[i].id = dup_string(src->players[i].id ? src->players[i].id : "p0");
        dst->players[i].name = dup_string(src->players[i].name ? src->players[i].name : "Player");
        if (!dst->players[i].id || !dst->players[i].name) {
            team_data_free_single(dst);
            return -1;
        }
        dst->players[i].speed = clamp_stat(src->players[i].speed);
        dst->players[i].power = clamp_stat(src->players[i].power);
    }
    return 0;
}

static void write_kit(FILE* fp, const char* tag, const TeamKit* kit, int indent_spaces)
{
    char c_jersey[8], c_stripe[8], c_sleeves[8], c_pants[8], c_panel[8], c_helmet[8], c_collar[8];
    kit_format_hex_color(kit->jersey, c_jersey);
    kit_format_hex_color(kit->jersey_stripe, c_stripe);
    kit_format_hex_color(kit->sleeves, c_sleeves);
    kit_format_hex_color(kit->pants, c_pants);
    kit_format_hex_color(kit->pants_panel, c_panel);
    kit_format_hex_color(kit->helmet, c_helmet);
    kit_format_hex_color(kit->collar, c_collar);

    write_indent(fp, indent_spaces);
    fprintf(
        fp,
        "<%s jersey=\"%s\" stripe=\"%s\" sleeves=\"%s\" pants=\"%s\" pants_panel=\"%s\" helmet=\"%s\" "
        "collar=\"%s\" pattern=\"%s\"%s />\n",
        tag, c_jersey, c_stripe, c_sleeves, c_pants, c_panel, c_helmet, c_collar, kit_pattern_name(kit->pattern),
        kit->pants_pinstripe ? " pants_pinstripe=\"1\"" : ""
    );
}

int team_data_write_xml(FILE* fp, const TeamData* team, int indent_spaces)
{
    if (!fp || !team || !team->id || !team->name || !team->players ||
        team->num_players < PLAYERS_IN_TEAM + JOKER_COUNT) {
        return -1;
    }

    write_indent(fp, indent_spaces);
    fputs("<team id=\"", fp);
    xml_write_escaped(fp, team->id);
    fputs("\">\n", fp);

    write_indent(fp, indent_spaces + 2);
    fputs("<team_name>", fp);
    xml_write_escaped(fp, team->name);
    fputs("</team_name>\n", fp);

    write_kit(fp, "kit", &team->kit, indent_spaces + 2);
    write_kit(fp, "alternate_kit", &team->alternate_kit, indent_spaces + 2);

    write_indent(fp, indent_spaces + 2);
    fputs("<players>\n", fp);
    for (int i = 0; i < team->num_players; i++) {
        const PlayerData* p = &team->players[i];
        write_indent(fp, indent_spaces + 4);
        fputs("<player id=\"", fp);
        xml_write_escaped(fp, p->id ? p->id : "p0");
        fputs("\"><name>", fp);
        xml_write_escaped(fp, p->name ? p->name : "Player");
        fprintf(fp, "</name><speed>%d</speed><power>%d</power></player>\n", clamp_stat(p->speed), clamp_stat(p->power));
    }
    write_indent(fp, indent_spaces + 2);
    fputs("</players>\n", fp);

    write_indent(fp, indent_spaces);
    fputs("</team>\n", fp);
    return ferror(fp) ? -1 : 0;
}

int save_teams_to_xml(const TeamData* teams, int num_teams, const char* filename)
{
    if (!teams || num_teams < 1 || num_teams > MAX_LOADED_TEAMS || !filename || filename[0] == '\0') {
        return -1;
    }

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

    int had_err = ferror(fp);
    if (fclose(fp) != 0 || had_err) return -1;
    return 0;
}

int team_catalog_set_club_name(TeamData* team, const char* name)
{
    if (!team || !name || name[0] == '\0') return -1;
    char* copy = dup_string(name);
    if (!copy) return -1;
    free(team->name);
    team->name = copy;
    team->is_custom = 1;
    return 0;
}

int team_catalog_set_player_name(PlayerData* player, const char* name)
{
    if (!player || !name || name[0] == '\0') return -1;
    char* copy = dup_string(name);
    if (!copy) return -1;
    free(player->name);
    player->name = copy;
    return 0;
}

int team_catalog_add_clone(TeamCatalog* cat, int source_index)
{
    if (!cat || !cat->teams || cat->count < 1 || cat->count >= MAX_LOADED_TEAMS) {
        return -1;
    }
    if (source_index < 0 || source_index >= cat->count) {
        source_index = 0;
    }

    // The Hall and Season saves can outlive a club's removal from the catalog.
    unsigned char entropy[16];
    if (platform_random_bytes(entropy, sizeof(entropy)) != 0) return -1;
    static const char digits[] = "0123456789abcdef";
    char new_id[2 * sizeof(entropy) + 2] = "c";
    for (size_t i = 0; i < sizeof(entropy); i++) {
        new_id[1 + 2 * i] = digits[entropy[i] >> 4];
        new_id[2 + 2 * i] = digits[entropy[i] & 15u];
    }
    if (find_team_by_id(cat->teams, cat->count, new_id) >= 0) return -1;

    TeamData cloned;
    if (team_data_clone(&cat->teams[source_index], &cloned) != 0) {
        return -1;
    }

    char new_name[64];
    snprintf(new_name, sizeof(new_name), "%s II", cloned.name ? cloned.name : "Club");
    char* id_copy = dup_string(new_id);
    char* name_copy = dup_string(new_name);
    if (!id_copy || !name_copy) {
        free(id_copy);
        free(name_copy);
        team_data_free_single(&cloned);
        return -1;
    }
    free(cloned.id);
    free(cloned.name);
    cloned.id = id_copy;
    cloned.name = name_copy;
    cloned.is_custom = 1;

    int new_count = cat->count + 1;
    TeamData* grown = (TeamData*)calloc((size_t)new_count, sizeof(TeamData));
    if (!grown) {
        team_data_free_single(&cloned);
        return -1;
    }
    memcpy(grown, cat->teams, sizeof(TeamData) * (size_t)cat->count);
    grown[cat->count] = cloned;
    free(cat->teams);
    cat->teams = grown;
    cat->count = new_count;
    return new_count - 1;
}

int team_catalog_remove_at(TeamCatalog* cat, int index)
{
    if (!cat || !cat->teams || cat->count <= 2) return -1;
    if (index < 0 || index >= cat->count) return -1;

    team_data_free_single(&cat->teams[index]);
    for (int i = index; i + 1 < cat->count; i++) {
        cat->teams[i] = cat->teams[i + 1];
    }
    cat->count--;
    memset(&cat->teams[cat->count], 0, sizeof(TeamData));
    return 0;
}

int team_data_equal(const TeamData* a, const TeamData* b)
{
    if (!a || !b) return 0;
    if (!a->id || !b->id || strcmp(a->id, b->id) != 0) return 0;
    if (!a->name || !b->name || strcmp(a->name, b->name) != 0) return 0;
    if (memcmp(&a->kit, &b->kit, sizeof(TeamKit)) != 0) return 0;
    if (memcmp(&a->alternate_kit, &b->alternate_kit, sizeof(TeamKit)) != 0) return 0;
    if (a->num_players != b->num_players) return 0;
    for (int i = 0; i < a->num_players; i++) {
        const PlayerData* pa = &a->players[i];
        const PlayerData* pb = &b->players[i];
        if (!pa->id || !pb->id || strcmp(pa->id, pb->id) != 0) return 0;
        if (!pa->name || !pb->name || strcmp(pa->name, pb->name) != 0) return 0;
        if (pa->speed != pb->speed || pa->power != pb->power) return 0;
    }
    return 1;
}

int club_save_file(const TeamData* club, const char* filename)
{
    if (!club || !filename || filename[0] == '\0') return -1;
    FILE* fp = fopen(filename, "w");
    if (!fp) return -1;
    fprintf(
        fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<club version=\"%d\" game_version=\"%s\">\n", CLUB_SAVE_SCHEMA,
        PNB_VERSION
    );
    if (team_data_write_xml(fp, club, 2) != 0) {
        fclose(fp);
        return -1;
    }
    fprintf(fp, "</club>\n");
    int had_err = ferror(fp);
    return (fclose(fp) != 0 || had_err) ? -1 : 0;
}

int club_save_tombstone(const char* club_id, const char* filename)
{
    if (!club_id || club_id[0] == '\0' || !filename || filename[0] == '\0') return -1;
    FILE* fp = fopen(filename, "w");
    if (!fp) return -1;
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<club_removed version=\"%d\" id=\"", CLUB_SAVE_SCHEMA);
    xml_write_escaped(fp, club_id);
    fprintf(fp, "\" />\n");
    int had_err = ferror(fp);
    return (fclose(fp) != 0 || had_err) ? -1 : 0;
}

int club_write_record(const void* club, const char* filename)
{
    return club_save_file(club, filename);
}

int club_write_tombstone(const void* club_id, const char* filename)
{
    return club_save_tombstone(club_id, filename);
}

int club_parse_xml_string(const char* xml_text, TeamData* out_team)
{
    if (!xml_text || !out_team) return -1;
    XmlNode* root = xml_parse_string(xml_text);
    if (!root) return -1;
    int rc = parse_single_club_root(root, out_team);
    xml_free(root);
    return rc;
}

int club_load_file(const char* filename, TeamData* out_team)
{
    if (!filename || !out_team) return -1;
    XmlNode* root = xml_parse_file(filename);
    if (!root) return -1;
    int rc = parse_single_club_root(root, out_team);
    xml_free(root);
    return rc;
}

int team_catalog_upsert(TeamCatalog* cat, TeamData* incoming)
{
    if (!cat || !incoming || !incoming->id) return -1;
    int existing = find_team_by_id(cat->teams, cat->count, incoming->id);
    if (existing >= 0) {
        team_data_free_single(&cat->teams[existing]);
        cat->teams[existing] = *incoming;
        memset(incoming, 0, sizeof(*incoming));
        return existing;
    }
    if (cat->count >= MAX_LOADED_TEAMS) {
        team_data_free_single(incoming);
        return -1;
    }
    int new_count = cat->count + 1;
    TeamData* grown = (TeamData*)calloc((size_t)new_count, sizeof(TeamData));
    if (!grown) {
        team_data_free_single(incoming);
        return -1;
    }
    if (cat->teams && cat->count > 0) memcpy(grown, cat->teams, sizeof(TeamData) * (size_t)cat->count);
    grown[cat->count] = *incoming;
    memset(incoming, 0, sizeof(*incoming));
    free(cat->teams);
    cat->teams = grown;
    cat->count = new_count;
    return new_count - 1;
}

int team_catalog_is_stock_id(const char* base_filename, const char* club_id)
{
    if (!base_filename || !club_id || club_id[0] == '\0') return 0;
    TeamCatalog stock = {0};
    if (fill_player_data(&stock, base_filename) != 0) return 0;
    int found = find_team_by_id(stock.teams, stock.count, club_id) >= 0;
    clean_player_data(&stock);
    return found;
}

int team_catalog_restore_imports(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir)
{
    TeamCatalog defaults = {0};
    if (!cat || load_catalog_imports(&defaults, base_filename, user_teams_dir) != 0) return -1;
    clean_player_data(cat);
    *cat = defaults;
    return 0;
}
