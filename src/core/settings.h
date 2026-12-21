#ifndef SETTINGS_H
#define SETTINGS_H

// Device-local settings (device/settings.cfg): versioned key=value file kept beside profile/.
// Currently stores the player's chosen language; CLI --lang and URL ?lang= override a single
// session without overwriting the stored preference.

#include "i18n.h"

#define SETTINGS_SCHEMA_VERSION 1

typedef struct {
    int has_language;
    Language language;
} DeviceSettings;

// Reads `path` into `out`. Missing files leave defaults (has_language = 0) and return 0.
// Unsupported future versions return -1 without modifying `out`.
int settings_load_file(const char* path, DeviceSettings* out);

// Writes versioned settings to `path`. Returns 0 on success, -1 on failure.
int settings_save_file(const char* path, const DeviceSettings* settings);

// Atomically persists `lang` to this device's settings file. Returns 0 on success, -1 on failure.
int settings_persist_language(Language lang);

#endif /* SETTINGS_H */
