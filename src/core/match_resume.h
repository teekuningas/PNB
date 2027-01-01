#ifndef MATCH_RESUME_H
#define MATCH_RESUME_H

// Local device recovery for a match in progress (<root>/device/resume.bin).
// Saves the blittable engine Worlds, AI controller memory, Season fixture reference, and match seat
// routing on pause, tab hide, or quiet between-pitch beats so a browser reload or phone tab suspend
// resumes the paused match instead of losing it. Never a portable profile record; a version or layout
// mismatch cleanly discards the file.

#include "input_router.h"
#include "menu_types.h"
#include "session.h"

// Persist the active human match (or its period-break transition) atomically. Returns 0 on success, -1 on failure.
int match_resume_save(const StateInfo* state, const InputRouter* router, unsigned int app_rng_seed, MenuMode menu_mode);

// Load and validate a saved match into `state`, `router`, `*app_rng_seed`, and `*out_menu_mode`.
// Returns 1 if a valid snapshot was restored (`MENU_ENTRY_NORMAL` resumes paused on SCREEN_GAME; a break mode
// re-enters SCREEN_MAIN_MENU at that break flow), 0 if no valid snapshot was present (corrupt/stale files removed).
int match_resume_load(StateInfo* state, InputRouter* router, unsigned int* app_rng_seed, MenuMode* out_menu_mode);

// Remove any saved match snapshot (called when a match ends, is abandoned, or a new match begins).
void match_resume_clear(void);

#endif /* MATCH_RESUME_H */
