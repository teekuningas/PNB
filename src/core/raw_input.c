#include "raw_input.h"

#include <string.h>

void raw_input_clear(RawInputState* raw)
{
    if (!raw) return;
    memset(raw, 0, sizeof(*raw));
    raw->pressed_key = PHYS_KEY_NONE;
}

void raw_input_push_key(RawInputState* raw, PhysicalKey key)
{
    if (!raw || key <= PHYS_KEY_NONE || key >= PHYS_KEY_COUNT) return;
    raw->pressed_key = key;
    if (key == PHYS_KEY_BACKSPACE) raw->backspace_pressed = 1;
    if (key == PHYS_KEY_ENTER) raw->confirm_pressed = 1;
    if (key == PHYS_KEY_ESCAPE) raw->cancel_pressed = 1;
}

void raw_input_keep_field_keys(
    unsigned char held[PHYS_KEY_COUNT], unsigned char keys_down[PHYS_KEY_COUNT], int field_takes_keys
)
{
    for (int k = 0; k < PHYS_KEY_COUNT; k++) {
        if (!keys_down[k]) {
            held[k] = 0;
        } else if (field_takes_keys) {
            held[k] = 1;
        }
        if (held[k]) keys_down[k] = 0;
    }
}

static int is_allowed_text_codepoint(unsigned int cp)
{
    // Safe printable ASCII (excluding XML control delimiters <, >, &, ") plus Latin-1 letters (ÅÄÖåäö etc.).
    if (cp >= 0x20u && cp <= 0x7Eu) {
        if (cp == '<' || cp == '>' || cp == '&' || cp == '"') return 0;
        return 1;
    }
    if (cp >= 0xC0u && cp <= 0xFFu && cp != 0xD7u && cp != 0xF7u) {
        return 1;
    }
    return 0;
}

static size_t encode_utf8(unsigned int cp, char out[4])
{
    if (cp < 0x80u) {
        out[0] = (char)cp;
        return 1u;
    }
    if (cp < 0x800u) {
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2u;
    }
    return 0u;
}

static size_t decode_next_utf8(const char* s, unsigned int* out_cp)
{
    unsigned char c0 = (unsigned char)s[0];
    if (c0 == 0u) return 0u;
    if ((c0 & 0x80u) == 0u) {
        *out_cp = c0;
        return 1u;
    }
    if ((c0 & 0xE0u) == 0xC0u && s[1] != '\0') {
        unsigned char c1 = (unsigned char)s[1];
        if ((c1 & 0xC0u) == 0x80u) {
            *out_cp = ((unsigned int)(c0 & 0x1Fu) << 6) | (unsigned int)(c1 & 0x3Fu);
            return 2u;
        }
    }
    *out_cp = 0u;
    return 1u;
}

void raw_input_push_codepoint(RawInputState* raw, unsigned int codepoint)
{
    if (!raw || !is_allowed_text_codepoint(codepoint)) return;
    char enc[4];
    size_t n = encode_utf8(codepoint, enc);
    if (n == 0u) return;
    size_t cur = strlen(raw->text_utf8);
    if (cur + n >= sizeof(raw->text_utf8)) return;
    memcpy(raw->text_utf8 + cur, enc, n);
    raw->text_utf8[cur + n] = '\0';
}

void raw_input_push_utf8(RawInputState* raw, const char* utf8)
{
    if (!raw || !utf8 || utf8[0] == '\0') return;
    unsigned int cp = 0u;
    size_t n = decode_next_utf8(utf8, &cp);
    // Only accept single-character key strings (ignores DOM named keys like "Enter", "Shift", "ArrowUp").
    if (n == 0u || utf8[n] != '\0') return;
    raw_input_push_codepoint(raw, cp);
}

static size_t count_utf8_codepoints(const char* s)
{
    size_t count = 0u;
    for (size_t i = 0u; s[i] != '\0'; i++) {
        if (((unsigned char)s[i] & 0xC0u) != 0x80u) {
            count++;
        }
    }
    return count;
}

int raw_input_edit_text(char* buf, size_t buf_size, size_t max_codepoints, const RawInputState* raw)
{
    if (!buf || buf_size == 0u || !raw) return 0;
    int changed = 0;

    if (raw->backspace_pressed) {
        size_t len = strlen(buf);
        if (len > 0u) {
            // Walk back past UTF-8 continuation bytes (10xxxxxx) to remove one full codepoint.
            do {
                len--;
            } while (len > 0u && ((unsigned char)buf[len] & 0xC0u) == 0x80u);
            buf[len] = '\0';
            changed = 1;
        }
    }

    const char* p = raw->text_utf8;
    while (*p != '\0') {
        unsigned int cp = 0u;
        size_t n = decode_next_utf8(p, &cp);
        if (n == 0u) break;
        p += n;
        if (!is_allowed_text_codepoint(cp)) continue;

        size_t cur_len = strlen(buf);
        size_t cur_chars = count_utf8_codepoints(buf);
        if (cur_chars >= max_codepoints) break;
        if (cur_len + n >= buf_size) break;

        char enc[4];
        size_t en = encode_utf8(cp, enc);
        if (en > 0u && cur_len + en < buf_size) {
            memcpy(buf + cur_len, enc, en);
            buf[cur_len + en] = '\0';
            changed = 1;
        }
    }

    return changed;
}
