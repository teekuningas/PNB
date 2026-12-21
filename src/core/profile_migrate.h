#ifndef PROFILE_MIGRATE_H
#define PROFILE_MIGRATE_H

// One-time, idempotent migration from legacy storage layouts into the unified
// `<root>/profile/{clubs,seasons,champions}` and `<root>/device/{controls.cfg,settings.cfg,diagnostics}` layout.
// Never deletes legacy files; skips any destination file that already exists.

// Migrates legacy files under `root_dir` using `base_teams_xml` to diff club customizations.
// `is_wasm`: 1 when legacy seasons lived directly in `<root>/season_N.xml`, 0 when in `<root>/saves/season_N.xml`.
// Returns 0 when nothing is left to migrate, 1 when a write failed (it is tried again on the next call), -1 on
// invalid arguments.
int profile_migrate_from_root(const char* root_dir, const char* base_teams_xml, int is_wasm);

// Runs `profile_migrate_from_root` on this platform's root directory.
void profile_migrate_if_needed(const char* base_teams_xml);

#endif /* PROFILE_MIGRATE_H */
