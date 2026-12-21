#include "key_config.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char* name;
    PhysicalKey key;
} KeyAlias;

static const KeyAlias KEY_ALIASES[] = {
    {"UP", PHYS_KEY_UP},
    {"ARROWUP", PHYS_KEY_UP},
    {"DOWN", PHYS_KEY_DOWN},
    {"ARROWDOWN", PHYS_KEY_DOWN},
    {"LEFT", PHYS_KEY_LEFT},
    {"ARROWLEFT", PHYS_KEY_LEFT},
    {"RIGHT", PHYS_KEY_RIGHT},
    {"ARROWRIGHT", PHYS_KEY_RIGHT},
    {"ENTER", PHYS_KEY_ENTER},
    {"RETURN", PHYS_KEY_ENTER},
    {"SPACE", PHYS_KEY_SPACE},
    {"SPACEBAR", PHYS_KEY_SPACE},
    {"TAB", PHYS_KEY_TAB},
    {"BACKSPACE", PHYS_KEY_BACKSPACE},
    {"ESCAPE", PHYS_KEY_ESCAPE},
    {"ESC", PHYS_KEY_ESCAPE},
    {"LEFTSHIFT", PHYS_KEY_LEFT_SHIFT},
    {"LSHIFT", PHYS_KEY_LEFT_SHIFT},
    {"RIGHTSHIFT", PHYS_KEY_RIGHT_SHIFT},
    {"RSHIFT", PHYS_KEY_RIGHT_SHIFT},
    {"LEFTCTRL", PHYS_KEY_LEFT_CTRL},
    {"LEFTCONTROL", PHYS_KEY_LEFT_CTRL},
    {"LCTRL", PHYS_KEY_LEFT_CTRL},
    {"RIGHTCTRL", PHYS_KEY_RIGHT_CTRL},
    {"RIGHTCONTROL", PHYS_KEY_RIGHT_CTRL},
    {"RCTRL", PHYS_KEY_RIGHT_CTRL},
    {"LEFTALT", PHYS_KEY_LEFT_ALT},
    {"LALT", PHYS_KEY_LEFT_ALT},
    {"RIGHTALT", PHYS_KEY_RIGHT_ALT},
    {"RALT", PHYS_KEY_RIGHT_ALT},
    {"COMMA", PHYS_KEY_COMMA},
    {",", PHYS_KEY_COMMA},
    {"PERIOD", PHYS_KEY_PERIOD},
    {"DOT", PHYS_KEY_PERIOD},
    {".", PHYS_KEY_PERIOD},
    {"SLASH", PHYS_KEY_SLASH},
    {"/", PHYS_KEY_SLASH},
    {"SEMICOLON", PHYS_KEY_SEMICOLON},
    {";", PHYS_KEY_SEMICOLON},
    {"APOSTROPHE", PHYS_KEY_APOSTROPHE},
    {"'", PHYS_KEY_APOSTROPHE},
    {"MINUS", PHYS_KEY_MINUS},
    {"-", PHYS_KEY_MINUS},
    {"EQUAL", PHYS_KEY_EQUAL},
    {"EQUALS", PHYS_KEY_EQUAL},
    {"=", PHYS_KEY_EQUAL},
    {"LEFTBRACKET", PHYS_KEY_LEFT_BRACKET},
    {"[", PHYS_KEY_LEFT_BRACKET},
    {"RIGHTBRACKET", PHYS_KEY_RIGHT_BRACKET},
    {"]", PHYS_KEY_RIGHT_BRACKET},
    {"BACKSLASH", PHYS_KEY_BACKSLASH},
    {"\\", PHYS_KEY_BACKSLASH},
    {"GRAVE", PHYS_KEY_GRAVE},
    {"`", PHYS_KEY_GRAVE},
    {"F1", PHYS_KEY_F1},
    {"F2", PHYS_KEY_F2},
    {"F3", PHYS_KEY_F3},
    {"F4", PHYS_KEY_F4},
    {"F5", PHYS_KEY_F5},
    {"F6", PHYS_KEY_F6},
    {"F7", PHYS_KEY_F7},
    {"F8", PHYS_KEY_F8},
    {"F9", PHYS_KEY_F9},
    {"F10", PHYS_KEY_F10},
    {"F11", PHYS_KEY_F11},
    {"F12", PHYS_KEY_F12},
};

static const char* const KEY_LABELS[LANG_COUNT][PHYS_KEY_COUNT] = {
    [LANG_FI] =
        {
            [PHYS_KEY_NONE] = "-",
            [PHYS_KEY_A] = "A",
            [PHYS_KEY_B] = "B",
            [PHYS_KEY_C] = "C",
            [PHYS_KEY_D] = "D",
            [PHYS_KEY_E] = "E",
            [PHYS_KEY_F] = "F",
            [PHYS_KEY_G] = "G",
            [PHYS_KEY_H] = "H",
            [PHYS_KEY_I] = "I",
            [PHYS_KEY_J] = "J",
            [PHYS_KEY_K] = "K",
            [PHYS_KEY_L] = "L",
            [PHYS_KEY_M] = "M",
            [PHYS_KEY_N] = "N",
            [PHYS_KEY_O] = "O",
            [PHYS_KEY_P] = "P",
            [PHYS_KEY_Q] = "Q",
            [PHYS_KEY_R] = "R",
            [PHYS_KEY_S] = "S",
            [PHYS_KEY_T] = "T",
            [PHYS_KEY_U] = "U",
            [PHYS_KEY_V] = "V",
            [PHYS_KEY_W] = "W",
            [PHYS_KEY_X] = "X",
            [PHYS_KEY_Y] = "Y",
            [PHYS_KEY_Z] = "Z",
            [PHYS_KEY_0] = "0",
            [PHYS_KEY_1] = "1",
            [PHYS_KEY_2] = "2",
            [PHYS_KEY_3] = "3",
            [PHYS_KEY_4] = "4",
            [PHYS_KEY_5] = "5",
            [PHYS_KEY_6] = "6",
            [PHYS_KEY_7] = "7",
            [PHYS_KEY_8] = "8",
            [PHYS_KEY_9] = "9",
            [PHYS_KEY_UP] = "Ylös",
            [PHYS_KEY_DOWN] = "Alas",
            [PHYS_KEY_LEFT] = "Vasen",
            [PHYS_KEY_RIGHT] = "Oikea",
            [PHYS_KEY_ENTER] = "Enter",
            [PHYS_KEY_SPACE] = "Välilyönti",
            [PHYS_KEY_TAB] = "Tab",
            [PHYS_KEY_BACKSPACE] = "Backspace",
            [PHYS_KEY_ESCAPE] = "Esc",
            [PHYS_KEY_LEFT_SHIFT] = "Vasen Shift",
            [PHYS_KEY_RIGHT_SHIFT] = "Oikea Shift",
            [PHYS_KEY_LEFT_CTRL] = "Vasen Ctrl",
            [PHYS_KEY_RIGHT_CTRL] = "Oikea Ctrl",
            [PHYS_KEY_LEFT_ALT] = "Vasen Alt",
            [PHYS_KEY_RIGHT_ALT] = "Oikea Alt",
            [PHYS_KEY_COMMA] = ",",
            [PHYS_KEY_PERIOD] = ".",
            [PHYS_KEY_SLASH] = "/",
            [PHYS_KEY_SEMICOLON] = ";",
            [PHYS_KEY_APOSTROPHE] = "'",
            [PHYS_KEY_MINUS] = "-",
            [PHYS_KEY_EQUAL] = "=",
            [PHYS_KEY_LEFT_BRACKET] = "[",
            [PHYS_KEY_RIGHT_BRACKET] = "]",
            [PHYS_KEY_BACKSLASH] = "\\",
            [PHYS_KEY_GRAVE] = "`",
            [PHYS_KEY_F1] = "F1",
            [PHYS_KEY_F2] = "F2",
            [PHYS_KEY_F3] = "F3",
            [PHYS_KEY_F4] = "F4",
            [PHYS_KEY_F5] = "F5",
            [PHYS_KEY_F6] = "F6",
            [PHYS_KEY_F7] = "F7",
            [PHYS_KEY_F8] = "F8",
            [PHYS_KEY_F9] = "F9",
            [PHYS_KEY_F10] = "F10",
            [PHYS_KEY_F11] = "F11",
            [PHYS_KEY_F12] = "F12",
        },
    [LANG_EN] = {
        [PHYS_KEY_NONE] = "-",
        [PHYS_KEY_A] = "A",
        [PHYS_KEY_B] = "B",
        [PHYS_KEY_C] = "C",
        [PHYS_KEY_D] = "D",
        [PHYS_KEY_E] = "E",
        [PHYS_KEY_F] = "F",
        [PHYS_KEY_G] = "G",
        [PHYS_KEY_H] = "H",
        [PHYS_KEY_I] = "I",
        [PHYS_KEY_J] = "J",
        [PHYS_KEY_K] = "K",
        [PHYS_KEY_L] = "L",
        [PHYS_KEY_M] = "M",
        [PHYS_KEY_N] = "N",
        [PHYS_KEY_O] = "O",
        [PHYS_KEY_P] = "P",
        [PHYS_KEY_Q] = "Q",
        [PHYS_KEY_R] = "R",
        [PHYS_KEY_S] = "S",
        [PHYS_KEY_T] = "T",
        [PHYS_KEY_U] = "U",
        [PHYS_KEY_V] = "V",
        [PHYS_KEY_W] = "W",
        [PHYS_KEY_X] = "X",
        [PHYS_KEY_Y] = "Y",
        [PHYS_KEY_Z] = "Z",
        [PHYS_KEY_0] = "0",
        [PHYS_KEY_1] = "1",
        [PHYS_KEY_2] = "2",
        [PHYS_KEY_3] = "3",
        [PHYS_KEY_4] = "4",
        [PHYS_KEY_5] = "5",
        [PHYS_KEY_6] = "6",
        [PHYS_KEY_7] = "7",
        [PHYS_KEY_8] = "8",
        [PHYS_KEY_9] = "9",
        [PHYS_KEY_UP] = "Up",
        [PHYS_KEY_DOWN] = "Down",
        [PHYS_KEY_LEFT] = "Left",
        [PHYS_KEY_RIGHT] = "Right",
        [PHYS_KEY_ENTER] = "Enter",
        [PHYS_KEY_SPACE] = "Space",
        [PHYS_KEY_TAB] = "Tab",
        [PHYS_KEY_BACKSPACE] = "Backspace",
        [PHYS_KEY_ESCAPE] = "Esc",
        [PHYS_KEY_LEFT_SHIFT] = "Left Shift",
        [PHYS_KEY_RIGHT_SHIFT] = "Right Shift",
        [PHYS_KEY_LEFT_CTRL] = "Left Ctrl",
        [PHYS_KEY_RIGHT_CTRL] = "Right Ctrl",
        [PHYS_KEY_LEFT_ALT] = "Left Alt",
        [PHYS_KEY_RIGHT_ALT] = "Right Alt",
        [PHYS_KEY_COMMA] = ",",
        [PHYS_KEY_PERIOD] = ".",
        [PHYS_KEY_SLASH] = "/",
        [PHYS_KEY_SEMICOLON] = ";",
        [PHYS_KEY_APOSTROPHE] = "'",
        [PHYS_KEY_MINUS] = "-",
        [PHYS_KEY_EQUAL] = "=",
        [PHYS_KEY_LEFT_BRACKET] = "[",
        [PHYS_KEY_RIGHT_BRACKET] = "]",
        [PHYS_KEY_BACKSLASH] = "\\",
        [PHYS_KEY_GRAVE] = "`",
        [PHYS_KEY_F1] = "F1",
        [PHYS_KEY_F2] = "F2",
        [PHYS_KEY_F3] = "F3",
        [PHYS_KEY_F4] = "F4",
        [PHYS_KEY_F5] = "F5",
        [PHYS_KEY_F6] = "F6",
        [PHYS_KEY_F7] = "F7",
        [PHYS_KEY_F8] = "F8",
        [PHYS_KEY_F9] = "F9",
        [PHYS_KEY_F10] = "F10",
        [PHYS_KEY_F11] = "F11",
        [PHYS_KEY_F12] = "F12",
    },
};

void key_config_set_defaults(KeyBindings* bindings)
{
    if (!bindings) return;

    bindings->pads[0].up = PHYS_KEY_UP;
    bindings->pads[0].down = PHYS_KEY_DOWN;
    bindings->pads[0].left = PHYS_KEY_LEFT;
    bindings->pads[0].right = PHYS_KEY_RIGHT;
    bindings->pads[0].action = PHYS_KEY_ENTER;
    bindings->pads[0].second_action = PHYS_KEY_RIGHT_SHIFT;
    bindings->pads[0].strafe_left = PHYS_KEY_COMMA;
    bindings->pads[0].strafe_right = PHYS_KEY_PERIOD;

    bindings->pads[1].up = PHYS_KEY_W;
    bindings->pads[1].down = PHYS_KEY_S;
    bindings->pads[1].left = PHYS_KEY_A;
    bindings->pads[1].right = PHYS_KEY_D;
    bindings->pads[1].action = PHYS_KEY_SPACE;
    bindings->pads[1].second_action = PHYS_KEY_LEFT_SHIFT;
    bindings->pads[1].strafe_left = PHYS_KEY_Q;
    bindings->pads[1].strafe_right = PHYS_KEY_E;

    bindings->pause = PHYS_KEY_ESCAPE;
}

// Normalize a token into uppercase ASCII, stripping spaces, underscores, and hyphens (except when
// the entire token is a single punctuation character like "-" or ",").
static size_t normalize_token(const char* src, char* dst, size_t dst_size)
{
    if (!src || !dst || dst_size == 0) return 0;

    while (*src != '\0' && isspace((unsigned char)*src))
        src++;
    const char* end = src + strlen(src);
    while (end > src && isspace((unsigned char)*(end - 1)))
        end--;

    size_t raw_len = (size_t)(end - src);
    if (raw_len == 1) {
        if (dst_size < 2) return 0;
        dst[0] = (char)toupper((unsigned char)src[0]);
        dst[1] = '\0';
        return 1;
    }

    size_t n = 0;
    for (const char* p = src; p < end && n + 1 < dst_size; p++) {
        if (*p == '_' || *p == '-' || isspace((unsigned char)*p)) continue;
        dst[n++] = (char)toupper((unsigned char)*p);
    }
    dst[n] = '\0';
    return n;
}

static PhysicalKey key_config_parse_key_name(const char* name)
{
    char norm[32];
    size_t len = normalize_token(name, norm, sizeof(norm));
    if (len == 0) return PHYS_KEY_NONE;

    if (len == 1) {
        if (norm[0] >= 'A' && norm[0] <= 'Z') {
            return (PhysicalKey)(PHYS_KEY_A + (norm[0] - 'A'));
        }
        if (norm[0] >= '0' && norm[0] <= '9') {
            return (PhysicalKey)(PHYS_KEY_0 + (norm[0] - '0'));
        }
    }

    size_t count = sizeof(KEY_ALIASES) / sizeof(KEY_ALIASES[0]);
    for (size_t i = 0; i < count; i++) {
        if (strcmp(norm, KEY_ALIASES[i].name) == 0) {
            return KEY_ALIASES[i].key;
        }
    }
    return PHYS_KEY_NONE;
}

typedef enum { SECTION_NONE = 0, SECTION_PLAYER1, SECTION_PLAYER2, SECTION_GLOBAL } ConfigSection;

static int apply_pad_field(PadBindings* pad, const char* key_norm, PhysicalKey value)
{
    if (strcmp(key_norm, "UP") == 0) {
        pad->up = value;
        return 1;
    }
    if (strcmp(key_norm, "DOWN") == 0) {
        pad->down = value;
        return 1;
    }
    if (strcmp(key_norm, "LEFT") == 0) {
        pad->left = value;
        return 1;
    }
    if (strcmp(key_norm, "RIGHT") == 0) {
        pad->right = value;
        return 1;
    }
    if (strcmp(key_norm, "ACTION") == 0) {
        pad->action = value;
        return 1;
    }
    if (strcmp(key_norm, "SECONDACTION") == 0) {
        pad->second_action = value;
        return 1;
    }
    if (strcmp(key_norm, "STRAFELEFT") == 0) {
        pad->strafe_left = value;
        return 1;
    }
    if (strcmp(key_norm, "STRAFERIGHT") == 0) {
        pad->strafe_right = value;
        return 1;
    }
    return 0;
}

static int parse_line(const char* line, ConfigSection* section, KeyBindings* bindings)
{
    const char* p = line;
    while (*p != '\0' && isspace((unsigned char)*p))
        p++;
    if (*p == '\0' || *p == '#' || *p == ';') return 0;

    if (*p == '[') {
        const char* close = strchr(p + 1, ']');
        if (!close) return 1;
        char sec_raw[32];
        size_t len = (size_t)(close - (p + 1));
        if (len >= sizeof(sec_raw)) return 1;
        memcpy(sec_raw, p + 1, len);
        sec_raw[len] = '\0';

        char sec_norm[32];
        normalize_token(sec_raw, sec_norm, sizeof(sec_norm));
        if (strcmp(sec_norm, "PLAYER1") == 0) {
            *section = SECTION_PLAYER1;
            return 0;
        }
        if (strcmp(sec_norm, "PLAYER2") == 0) {
            *section = SECTION_PLAYER2;
            return 0;
        }
        if (strcmp(sec_norm, "GLOBAL") == 0) {
            *section = SECTION_GLOBAL;
            return 0;
        }
        *section = SECTION_NONE;
        return 1;
    }

    const char* eq = strchr(p, '=');
    if (!eq) return 1;

    char lhs_raw[64];
    size_t lhs_len = (size_t)(eq - p);
    if (lhs_len >= sizeof(lhs_raw)) return 1;
    memcpy(lhs_raw, p, lhs_len);
    lhs_raw[lhs_len] = '\0';

    // Strip inline comments after value (unless the value itself is ';')
    char rhs_raw[64];
    const char* val_start = eq + 1;
    while (*val_start != '\0' && isspace((unsigned char)*val_start))
        val_start++;
    size_t rhs_len = 0;
    while (val_start[rhs_len] != '\0' && rhs_len + 1 < sizeof(rhs_raw)) {
        if (val_start[rhs_len] == '#' || (val_start[rhs_len] == ';' && rhs_len > 0)) break;
        rhs_raw[rhs_len] = val_start[rhs_len];
        rhs_len++;
    }
    rhs_raw[rhs_len] = '\0';

    char key_norm[64];
    normalize_token(lhs_raw, key_norm, sizeof(key_norm));
    if (*section == SECTION_NONE && strcmp(key_norm, "VERSION") == 0) {
        char val_norm[16];
        normalize_token(rhs_raw, val_norm, sizeof(val_norm));
        return strcmp(val_norm, "1") == 0 ? 0 : 1;
    }
    PhysicalKey parsed = key_config_parse_key_name(rhs_raw);
    if (parsed == PHYS_KEY_NONE) return 1;

    if (*section == SECTION_PLAYER1) {
        return apply_pad_field(&bindings->pads[0], key_norm, parsed) ? 0 : 1;
    }
    if (*section == SECTION_PLAYER2) {
        return apply_pad_field(&bindings->pads[1], key_norm, parsed) ? 0 : 1;
    }
    if (*section == SECTION_GLOBAL) {
        if (strcmp(key_norm, "PAUSE") == 0) {
            bindings->pause = parsed;
            return 0;
        }
        return 1;
    }
    return 1;
}

static const char* skip_utf8_bom(const char* text)
{
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) {
        return text + 3;
    }
    return text;
}

int key_config_parse_string(const char* text, KeyBindings* bindings)
{
    if (!text || !bindings) return 0;

    ConfigSection section = SECTION_NONE;
    int bad_lines = 0;
    const char* cursor = skip_utf8_bom(text);

    while (*cursor != '\0') {
        const char* nl = strchr(cursor, '\n');
        size_t len = nl ? (size_t)(nl - cursor) : strlen(cursor);

        char line[256];
        if (len >= sizeof(line)) {
            bad_lines++;
        } else {
            memcpy(line, cursor, len);
            line[len] = '\0';
            if (len > 0 && line[len - 1] == '\r') {
                line[len - 1] = '\0';
            }
            bad_lines += parse_line(line, &section, bindings);
        }

        if (!nl) break;
        cursor = nl + 1;
    }

    return bad_lines;
}

int key_config_load_overlay_file(const char* path, KeyBindings* bindings)
{
    if (!bindings || !path || path[0] == '\0') return 0;

    FILE* fp = fopen(path, "r");
    if (!fp) {
        return 0;
    }

    ConfigSection section = SECTION_NONE;
    int bad_lines = 0;
    int first_line = 1;
    char line[256];
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
            int ch = fgetc(fp);
            if (ch != EOF && ch != '\n') {
                while ((ch = fgetc(fp)) != EOF && ch != '\n') {
                }
                bad_lines++;
                first_line = 0;
                continue;
            }
        }
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        const char* parsed_line = first_line ? skip_utf8_bom(line) : line;
        first_line = 0;
        bad_lines += parse_line(parsed_line, &section, bindings);
    }

    fclose(fp);
    return bad_lines;
}

int key_config_load_file(const char* path, KeyBindings* bindings)
{
    if (!bindings) return 0;
    key_config_set_defaults(bindings);
    return key_config_load_overlay_file(path, bindings);
}

static const char* key_config_token(PhysicalKey key)
{
    static const char* const KEY_TOKENS[PHYS_KEY_COUNT] = {
        [PHYS_KEY_NONE] = "",
        [PHYS_KEY_A] = "A",
        [PHYS_KEY_B] = "B",
        [PHYS_KEY_C] = "C",
        [PHYS_KEY_D] = "D",
        [PHYS_KEY_E] = "E",
        [PHYS_KEY_F] = "F",
        [PHYS_KEY_G] = "G",
        [PHYS_KEY_H] = "H",
        [PHYS_KEY_I] = "I",
        [PHYS_KEY_J] = "J",
        [PHYS_KEY_K] = "K",
        [PHYS_KEY_L] = "L",
        [PHYS_KEY_M] = "M",
        [PHYS_KEY_N] = "N",
        [PHYS_KEY_O] = "O",
        [PHYS_KEY_P] = "P",
        [PHYS_KEY_Q] = "Q",
        [PHYS_KEY_R] = "R",
        [PHYS_KEY_S] = "S",
        [PHYS_KEY_T] = "T",
        [PHYS_KEY_U] = "U",
        [PHYS_KEY_V] = "V",
        [PHYS_KEY_W] = "W",
        [PHYS_KEY_X] = "X",
        [PHYS_KEY_Y] = "Y",
        [PHYS_KEY_Z] = "Z",
        [PHYS_KEY_0] = "0",
        [PHYS_KEY_1] = "1",
        [PHYS_KEY_2] = "2",
        [PHYS_KEY_3] = "3",
        [PHYS_KEY_4] = "4",
        [PHYS_KEY_5] = "5",
        [PHYS_KEY_6] = "6",
        [PHYS_KEY_7] = "7",
        [PHYS_KEY_8] = "8",
        [PHYS_KEY_9] = "9",
        [PHYS_KEY_UP] = "Up",
        [PHYS_KEY_DOWN] = "Down",
        [PHYS_KEY_LEFT] = "Left",
        [PHYS_KEY_RIGHT] = "Right",
        [PHYS_KEY_ENTER] = "Enter",
        [PHYS_KEY_SPACE] = "Space",
        [PHYS_KEY_TAB] = "Tab",
        [PHYS_KEY_BACKSPACE] = "Backspace",
        [PHYS_KEY_ESCAPE] = "Escape",
        [PHYS_KEY_LEFT_SHIFT] = "LeftShift",
        [PHYS_KEY_RIGHT_SHIFT] = "RightShift",
        [PHYS_KEY_LEFT_CTRL] = "LeftCtrl",
        [PHYS_KEY_RIGHT_CTRL] = "RightCtrl",
        [PHYS_KEY_LEFT_ALT] = "LeftAlt",
        [PHYS_KEY_RIGHT_ALT] = "RightAlt",
        [PHYS_KEY_COMMA] = "Comma",
        [PHYS_KEY_PERIOD] = "Period",
        [PHYS_KEY_SLASH] = "Slash",
        [PHYS_KEY_SEMICOLON] = "Semicolon",
        [PHYS_KEY_APOSTROPHE] = "Apostrophe",
        [PHYS_KEY_MINUS] = "Minus",
        [PHYS_KEY_EQUAL] = "Equal",
        [PHYS_KEY_LEFT_BRACKET] = "LeftBracket",
        [PHYS_KEY_RIGHT_BRACKET] = "RightBracket",
        [PHYS_KEY_BACKSLASH] = "Backslash",
        [PHYS_KEY_GRAVE] = "Grave",
        [PHYS_KEY_F1] = "F1",
        [PHYS_KEY_F2] = "F2",
        [PHYS_KEY_F3] = "F3",
        [PHYS_KEY_F4] = "F4",
        [PHYS_KEY_F5] = "F5",
        [PHYS_KEY_F6] = "F6",
        [PHYS_KEY_F7] = "F7",
        [PHYS_KEY_F8] = "F8",
        [PHYS_KEY_F9] = "F9",
        [PHYS_KEY_F10] = "F10",
        [PHYS_KEY_F11] = "F11",
        [PHYS_KEY_F12] = "F12",
    };
    if (key <= PHYS_KEY_NONE || key >= PHYS_KEY_COUNT) return "";
    return KEY_TOKENS[key] ? KEY_TOKENS[key] : "";
}

int key_config_save_file(const char* path, const KeyBindings* bindings)
{
    if (!path || path[0] == '\0' || !bindings) return -1;

    FILE* fp = fopen(path, "w");
    if (!fp) return -1;

    fprintf(fp, "# PNB keyboard bindings (saved by Controls menu)\n");
    fprintf(fp, "version = 1\n\n");
    for (int p = 0; p < HUMAN_PAD_COUNT; p++) {
        const PadBindings* b = &bindings->pads[p];
        fprintf(fp, "[player%d]\n", p + 1);
        fprintf(fp, "up = %s\n", key_config_token(b->up));
        fprintf(fp, "down = %s\n", key_config_token(b->down));
        fprintf(fp, "left = %s\n", key_config_token(b->left));
        fprintf(fp, "right = %s\n", key_config_token(b->right));
        fprintf(fp, "action = %s\n", key_config_token(b->action));
        fprintf(fp, "second_action = %s\n", key_config_token(b->second_action));
        fprintf(fp, "strafe_left = %s\n", key_config_token(b->strafe_left));
        fprintf(fp, "strafe_right = %s\n\n", key_config_token(b->strafe_right));
    }
    fprintf(fp, "[global]\n");
    fprintf(fp, "pause = %s\n", key_config_token(bindings->pause));

    int had_err = ferror(fp);
    if (fclose(fp) != 0 || had_err) return -1;
    return 0;
}

static PhysicalKey* slot_ptr(KeyBindings* bindings, KeyBindSlot slot)
{
    if (!bindings) return NULL;
    switch (slot) {
    case KEY_BIND_P1_UP:
        return &bindings->pads[0].up;
    case KEY_BIND_P1_DOWN:
        return &bindings->pads[0].down;
    case KEY_BIND_P1_LEFT:
        return &bindings->pads[0].left;
    case KEY_BIND_P1_RIGHT:
        return &bindings->pads[0].right;
    case KEY_BIND_P1_ACTION:
        return &bindings->pads[0].action;
    case KEY_BIND_P1_SECOND_ACTION:
        return &bindings->pads[0].second_action;
    case KEY_BIND_P1_STRAFE_LEFT:
        return &bindings->pads[0].strafe_left;
    case KEY_BIND_P1_STRAFE_RIGHT:
        return &bindings->pads[0].strafe_right;
    case KEY_BIND_P2_UP:
        return &bindings->pads[1].up;
    case KEY_BIND_P2_DOWN:
        return &bindings->pads[1].down;
    case KEY_BIND_P2_LEFT:
        return &bindings->pads[1].left;
    case KEY_BIND_P2_RIGHT:
        return &bindings->pads[1].right;
    case KEY_BIND_P2_ACTION:
        return &bindings->pads[1].action;
    case KEY_BIND_P2_SECOND_ACTION:
        return &bindings->pads[1].second_action;
    case KEY_BIND_P2_STRAFE_LEFT:
        return &bindings->pads[1].strafe_left;
    case KEY_BIND_P2_STRAFE_RIGHT:
        return &bindings->pads[1].strafe_right;
    case KEY_BIND_PAUSE:
        return &bindings->pause;
    case KEY_BIND_SLOT_COUNT:
        break;
    }
    return NULL;
}

PhysicalKey key_config_get_slot(const KeyBindings* bindings, KeyBindSlot slot)
{
    if (!bindings) return PHYS_KEY_NONE;
    switch (slot) {
    case KEY_BIND_P1_UP:
        return bindings->pads[0].up;
    case KEY_BIND_P1_DOWN:
        return bindings->pads[0].down;
    case KEY_BIND_P1_LEFT:
        return bindings->pads[0].left;
    case KEY_BIND_P1_RIGHT:
        return bindings->pads[0].right;
    case KEY_BIND_P1_ACTION:
        return bindings->pads[0].action;
    case KEY_BIND_P1_SECOND_ACTION:
        return bindings->pads[0].second_action;
    case KEY_BIND_P1_STRAFE_LEFT:
        return bindings->pads[0].strafe_left;
    case KEY_BIND_P1_STRAFE_RIGHT:
        return bindings->pads[0].strafe_right;
    case KEY_BIND_P2_UP:
        return bindings->pads[1].up;
    case KEY_BIND_P2_DOWN:
        return bindings->pads[1].down;
    case KEY_BIND_P2_LEFT:
        return bindings->pads[1].left;
    case KEY_BIND_P2_RIGHT:
        return bindings->pads[1].right;
    case KEY_BIND_P2_ACTION:
        return bindings->pads[1].action;
    case KEY_BIND_P2_SECOND_ACTION:
        return bindings->pads[1].second_action;
    case KEY_BIND_P2_STRAFE_LEFT:
        return bindings->pads[1].strafe_left;
    case KEY_BIND_P2_STRAFE_RIGHT:
        return bindings->pads[1].strafe_right;
    case KEY_BIND_PAUSE:
        return bindings->pause;
    case KEY_BIND_SLOT_COUNT:
        break;
    }
    return PHYS_KEY_NONE;
}

void key_config_rebind_slot(KeyBindings* bindings, KeyBindSlot slot, PhysicalKey new_key)
{
    if (!bindings || new_key <= PHYS_KEY_NONE || new_key >= PHYS_KEY_COUNT) return;
    PhysicalKey* target = slot_ptr(bindings, slot);
    if (!target) return;
    PhysicalKey old_key = *target;
    if (old_key == new_key) return;

    // If another slot already holds `new_key`, swap keys so no action is left unbound.
    for (int s = 0; s < KEY_BIND_SLOT_COUNT; s++) {
        if ((KeyBindSlot)s == slot) continue;
        PhysicalKey* other = slot_ptr(bindings, (KeyBindSlot)s);
        if (other && *other == new_key) {
            *other = old_key;
        }
    }
    *target = new_key;
}

const char* key_config_key_label(PhysicalKey key, Language lang)
{
    if (lang < 0 || lang >= LANG_COUNT) lang = LANG_FI;
    if (key < 0 || key >= PHYS_KEY_COUNT) key = PHYS_KEY_NONE;
    return KEY_LABELS[lang][key] ? KEY_LABELS[lang][key] : "-";
}

void key_config_format_directions(const PadBindings* pad, Language lang, int compact, char* out, size_t out_size)
{
    if (!out || out_size == 0) return;
    if (!pad) {
        out[0] = '\0';
        return;
    }

    if (pad->up == PHYS_KEY_UP && pad->down == PHYS_KEY_DOWN && pad->left == PHYS_KEY_LEFT &&
        pad->right == PHYS_KEY_RIGHT) {
        const char* label;
        if (compact) {
            label = (lang == LANG_EN) ? "Arrows" : "Nuolet";
        } else {
            label = (lang == LANG_EN) ? "Arrow keys" : "Nuolinäppäimet";
        }
        snprintf(out, out_size, "%s", label);
        return;
    }

    snprintf(
        out, out_size, "%s, %s, %s, %s", key_config_key_label(pad->up, lang), key_config_key_label(pad->left, lang),
        key_config_key_label(pad->down, lang), key_config_key_label(pad->right, lang)
    );
}

void key_config_load_with_user_file(const char* base_path, const char* user_path, KeyBindings* bindings)
{
    if (!bindings) return;
    int bad_lines = key_config_load_file(base_path, bindings);
    if (bad_lines > 0 && base_path) {
        printf("Warning: ignored %d unrecognized line(s) in %s.\n", bad_lines, base_path);
    }
    if (user_path && user_path[0] != '\0') {
        int user_bad_lines = key_config_load_overlay_file(user_path, bindings);
        if (user_bad_lines > 0) {
            printf("Warning: ignored %d unrecognized line(s) in %s.\n", user_bad_lines, user_path);
        }
    }
}

int key_config_is_bound(const KeyBindings* bindings, PhysicalKey key)
{
    if (!bindings || key == PHYS_KEY_NONE) return 0;
    if (bindings->pause == key) return 1;
    for (int pad = 0; pad < HUMAN_PAD_COUNT; pad++) {
        const PadBindings* b = &bindings->pads[pad];
        if (b->up == key || b->down == key || b->left == key || b->right == key || b->action == key ||
            b->second_action == key || b->strafe_left == key || b->strafe_right == key) {
            return 1;
        }
    }
    return 0;
}
