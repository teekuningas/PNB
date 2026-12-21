#ifndef FILL_PLAYER_DATA_H
#define FILL_PLAYER_DATA_H

#include <stdio.h>
#include "team_data.h"
#include "tiny_xml.h"

// Load and validate 1..MAX_LOADED_TEAMS clubs with two kits from a single XML file.
int fill_player_data(TeamCatalog* cat, const char* filename);

// Load the player's profile club directory (`profile/clubs/`): shipped `base_filename` first, then
// each `<club version="1">`, `<club_removed version="1">`, or legacy `<team>`/`<teams>` file in
// sorted order. Falls back safely to `base_filename` if removals leave fewer than 2 clubs.
int fill_player_data_from_profile(TeamCatalog* cat, const char* base_filename, const char* profile_clubs_dir);

// Legacy loader kept for migration and drop-in directory tests.
int fill_player_data_with_user_dir(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir);
int team_catalog_editor_path(char* path, size_t size, const char* user_teams_dir);

int clean_player_data(TeamCatalog* cat);

// Single-club lifetime & XML serialization helpers (shared by Clubs Editor, export/import, and Season snapshots).
void team_data_free_single(TeamData* team);
int team_data_clone(const TeamData* src, TeamData* dst);
int team_data_equal(const TeamData* a, const TeamData* b);
int team_data_parse_xml_node(const XmlNode* team_node, int is_custom, TeamData* out_team);
int team_data_write_xml(FILE* fp, const TeamData* team, int indent_spaces);
int save_teams_to_xml(const TeamData* teams, int num_teams, const char* filename);

// Versioned single-club record I/O (`<club version="1">` and `<club_removed version="1">`).
int club_save_file(const TeamData* club, const char* filename);
int club_save_tombstone(const char* club_id, const char* filename);
int club_parse_xml_string(const char* xml_text, TeamData* out_team);
int club_load_file(const char* filename, TeamData* out_team);
// The same two as record writers (platform.h): a TeamData, and the id of the club removed.
int club_write_record(const void* club, const char* filename);
int club_write_tombstone(const void* club_id, const char* filename);

// Dynamic catalog mutation helpers for the in-game Clubs Editor.
int team_catalog_add_clone(TeamCatalog* cat, int source_index);
int team_catalog_upsert(TeamCatalog* cat, TeamData* incoming);
int team_catalog_remove_at(TeamCatalog* cat, int index);
int team_catalog_set_club_name(TeamData* team, const char* name);
int team_catalog_set_player_name(PlayerData* player, const char* name);
int team_catalog_is_stock_id(const char* base_filename, const char* club_id);
// Reload the shipped clubs and imports without the editor's saved catalog.
int team_catalog_restore_imports(TeamCatalog* cat, const char* base_filename, const char* user_teams_dir);

#endif /* FILL_PLAYER_DATA_H */
