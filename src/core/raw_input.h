#ifndef RAW_INPUT_H
#define RAW_INPUT_H

// Platform-independent 1-tick raw keyboard & UTF-8 text capture for client menus
// (Controls rebinding and Clubs text editing). Never enters the simulation engine.

#include <stddef.h>
#include "key_config.h"

#define RAW_INPUT_TEXT_MAX 32

typedef struct {
    PhysicalKey pressed_key; // Most recent physical key pressed this tick (PHYS_KEY_NONE if none)
    char text_utf8[RAW_INPUT_TEXT_MAX]; // Printable UTF-8 characters typed this tick (NUL-terminated)
    int backspace_pressed; // 1 if Backspace was pressed this tick
    int confirm_pressed; // 1 if Enter was pressed this tick
    int cancel_pressed; // 1 if Escape was pressed this tick
} RawInputState;

// Reset all latched 1-tick raw input events.
void raw_input_clear(RawInputState* raw);

// Latch a newly pressed physical key (also updates backspace/confirm/cancel flags when appropriate).
void raw_input_push_key(RawInputState* raw, PhysicalKey key);

// Latch a typed Unicode codepoint (encoded as UTF-8 if printable and supported by PNB's font atlas).
void raw_input_push_codepoint(RawInputState* raw, unsigned int codepoint);

// Latch a UTF-8 string from a DOM KeyboardEvent.key (ignored for multi-codepoint names like "Enter").
void raw_input_push_utf8(RawInputState* raw, const char* utf8);

// A key that goes down while a field takes keys is the field's until it lifts, and never a command: the Enter that
// names a club or the Escape that cancels a binding does not also choose or step back once the field has closed. `held`
// remembers those keys from tick to tick; they are taken out of `keys_down`.
void raw_input_keep_field_keys(
    unsigned char held[PHYS_KEY_COUNT], unsigned char keys_down[PHYS_KEY_COUNT], int field_takes_keys
);
// Apply one tick of raw text editing (append allowed printable characters, UTF-8-aware backspace)
// to `buf` (capacity `buf_size`, capped at `max_codepoints` characters). Returns 1 if `buf` changed.
int raw_input_edit_text(char* buf, size_t buf_size, size_t max_codepoints, const RawInputState* raw);

#endif /* RAW_INPUT_H */
