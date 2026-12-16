#include "tiny_xml.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define XML_MAX_DEPTH 32
#define XML_MAX_FILE_BYTES (4u * 1024u * 1024u)

typedef struct {
    const char* p;
    int error;
} XmlParser;

static int is_name_start(unsigned char c)
{
    return isalpha(c) || c == '_' || c == ':';
}

static int is_name_char(unsigned char c)
{
    return isalnum(c) || c == '_' || c == '-' || c == '.' || c == ':';
}

static void skip_ws(XmlParser* xp)
{
    while (*xp->p != '\0' && isspace((unsigned char)*xp->p)) {
        xp->p++;
    }
}

static char* dup_range(const char* start, size_t len)
{
    char* out = (char*)malloc(len + 1);
    if (out == NULL) return NULL;
    if (len > 0) memcpy(out, start, len);
    out[len] = '\0';
    return out;
}

static size_t encode_utf8(uint32_t cp, char out[4])
{
    if (cp == 0 || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
        return 0;
    }
    if (cp <= 0x7Fu) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp <= 0x7FFu) {
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp <= 0xFFFFu) {
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    out[0] = (char)(0xF0u | (cp >> 18));
    out[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
    out[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    out[3] = (char)(0x80u | (cp & 0x3Fu));
    return 4;
}

// Decode XML entities (&amp;, &lt;, &gt;, &quot;, &apos;, &#NNN;, &#xHHH;) from [start, start+len).
static char* decode_entities(const char* start, size_t len)
{
    // Decoded text is never longer than raw XML text (every entity is >= 4 bytes, output <= 4 bytes).
    char* out = (char*)malloc(len + 1);
    if (out == NULL) return NULL;

    size_t r = 0;
    size_t w = 0;
    while (r < len) {
        if (start[r] == '&') {
            const char* semi = (const char*)memchr(start + r + 1, ';', len - r - 1);
            if (semi != NULL) {
                size_t elen = (size_t)(semi - (start + r + 1));
                const char* ent = start + r + 1;
                if (elen == 3 && memcmp(ent, "amp", 3) == 0) {
                    out[w++] = '&';
                    r = (size_t)(semi - start) + 1;
                    continue;
                }
                if (elen == 2 && memcmp(ent, "lt", 2) == 0) {
                    out[w++] = '<';
                    r = (size_t)(semi - start) + 1;
                    continue;
                }
                if (elen == 2 && memcmp(ent, "gt", 2) == 0) {
                    out[w++] = '>';
                    r = (size_t)(semi - start) + 1;
                    continue;
                }
                if (elen == 4 && memcmp(ent, "quot", 4) == 0) {
                    out[w++] = '"';
                    r = (size_t)(semi - start) + 1;
                    continue;
                }
                if (elen == 4 && memcmp(ent, "apos", 4) == 0) {
                    out[w++] = '\'';
                    r = (size_t)(semi - start) + 1;
                    continue;
                }
                if (elen >= 2 && ent[0] == '#') {
                    uint32_t cp = 0;
                    int ok = 1;
                    size_t i = 1;
                    int hex = (ent[1] == 'x' || ent[1] == 'X');
                    if (hex) i = 2;
                    if (i >= elen) ok = 0;
                    for (; i < elen && ok; i++) {
                        unsigned char ch = (unsigned char)ent[i];
                        uint32_t digit;
                        if (ch >= '0' && ch <= '9') {
                            digit = (uint32_t)(ch - '0');
                        } else if (hex && ch >= 'a' && ch <= 'f') {
                            digit = (uint32_t)(10 + (ch - 'a'));
                        } else if (hex && ch >= 'A' && ch <= 'F') {
                            digit = (uint32_t)(10 + (ch - 'A'));
                        } else {
                            ok = 0;
                            break;
                        }
                        if (cp > 0x10FFFFu) {
                            ok = 0;
                            break;
                        }
                        cp = cp * (hex ? 16u : 10u) + digit;
                    }
                    char utf8[4];
                    size_t n = ok ? encode_utf8(cp, utf8) : 0;
                    if (n > 0) {
                        memcpy(out + w, utf8, n);
                        w += n;
                        r = (size_t)(semi - start) + 1;
                        continue;
                    }
                }
            }
        }
        out[w++] = start[r++];
    }

    out[w] = '\0';
    return out;
}

static char* parse_name(XmlParser* xp)
{
    if (!is_name_start((unsigned char)*xp->p)) {
        xp->error = 1;
        return NULL;
    }
    const char* start = xp->p++;
    while (is_name_char((unsigned char)*xp->p)) {
        xp->p++;
    }
    char* name = dup_range(start, (size_t)(xp->p - start));
    if (name == NULL) xp->error = 1;
    return name;
}

static int skip_misc(XmlParser* xp)
{
    for (;;) {
        skip_ws(xp);
        if (strncmp(xp->p, "<!--", 4) == 0) {
            const char* end = strstr(xp->p + 4, "-->");
            if (end == NULL) {
                xp->error = 1;
                return 0;
            }
            xp->p = end + 3;
        } else if (strncmp(xp->p, "<?", 2) == 0) {
            const char* end = strstr(xp->p + 2, "?>");
            if (end == NULL) {
                xp->error = 1;
                return 0;
            }
            xp->p = end + 2;
        } else if (strncmp(xp->p, "<!", 2) == 0) {
            const char* end = strchr(xp->p + 2, '>');
            if (end == NULL) {
                xp->error = 1;
                return 0;
            }
            xp->p = end + 1;
        } else {
            return 1;
        }
    }
}

static int append_text(XmlNode* node, const char* raw, size_t len)
{
    const char* start = raw;
    const char* end = raw + len;
    while (start < end && isspace((unsigned char)*start))
        start++;
    while (end > start && isspace((unsigned char)*(end - 1)))
        end--;
    if (start == end) return 1;

    char* decoded = decode_entities(start, (size_t)(end - start));
    if (decoded == NULL) return 0;

    if (node->text == NULL) {
        node->text = decoded;
        return 1;
    }

    size_t old_len = strlen(node->text);
    size_t add_len = strlen(decoded);
    char* combined = (char*)malloc(old_len + add_len + 1);
    if (combined == NULL) {
        free(decoded);
        return 0;
    }
    memcpy(combined, node->text, old_len);
    memcpy(combined + old_len, decoded, add_len + 1);
    free(node->text);
    free(decoded);
    node->text = combined;
    return 1;
}

static XmlNode* parse_element(XmlParser* xp, int depth)
{
    if (depth > XML_MAX_DEPTH || *xp->p != '<') {
        xp->error = 1;
        return NULL;
    }
    xp->p++; // consume '<'

    char* tag = parse_name(xp);
    if (tag == NULL) return NULL;

    XmlNode* node = (XmlNode*)calloc(1, sizeof(XmlNode));
    if (node == NULL) {
        free(tag);
        xp->error = 1;
        return NULL;
    }
    node->tag = tag;

    XmlAttr** attr_tail = &node->attrs;
    for (;;) {
        skip_ws(xp);
        if (*xp->p == '\0') {
            xp->error = 1;
            xml_free(node);
            return NULL;
        }
        if (xp->p[0] == '/' && xp->p[1] == '>') {
            xp->p += 2;
            return node;
        }
        if (*xp->p == '>') {
            xp->p++;
            break;
        }

        char* attr_name = parse_name(xp);
        if (attr_name == NULL) {
            xml_free(node);
            return NULL;
        }
        skip_ws(xp);
        if (*xp->p != '=') {
            free(attr_name);
            xp->error = 1;
            xml_free(node);
            return NULL;
        }
        xp->p++;
        skip_ws(xp);
        char quote = *xp->p;
        if (quote != '"' && quote != '\'') {
            free(attr_name);
            xp->error = 1;
            xml_free(node);
            return NULL;
        }
        xp->p++;
        const char* val_start = xp->p;
        while (*xp->p != '\0' && *xp->p != quote) {
            xp->p++;
        }
        if (*xp->p != quote) {
            free(attr_name);
            xp->error = 1;
            xml_free(node);
            return NULL;
        }
        char* attr_val = decode_entities(val_start, (size_t)(xp->p - val_start));
        xp->p++; // consume closing quote

        XmlAttr* attr = (XmlAttr*)calloc(1, sizeof(XmlAttr));
        if (attr == NULL || attr_val == NULL) {
            free(attr_name);
            free(attr_val);
            free(attr);
            xp->error = 1;
            xml_free(node);
            return NULL;
        }
        attr->name = attr_name;
        attr->value = attr_val;
        *attr_tail = attr;
        attr_tail = &attr->next;
    }

    XmlNode** child_tail = &node->first_child;
    for (;;) {
        const char* text_start = xp->p;
        while (*xp->p != '\0' && *xp->p != '<') {
            xp->p++;
        }
        if (*xp->p == '\0') {
            xp->error = 1;
            xml_free(node);
            return NULL;
        }
        if (xp->p > text_start) {
            if (!append_text(node, text_start, (size_t)(xp->p - text_start))) {
                xp->error = 1;
                xml_free(node);
                return NULL;
            }
        }

        if (strncmp(xp->p, "<!--", 4) == 0 || strncmp(xp->p, "<?", 2) == 0 || strncmp(xp->p, "<!", 2) == 0) {
            if (!skip_misc(xp)) {
                xml_free(node);
                return NULL;
            }
            continue;
        }

        if (xp->p[1] == '/') {
            xp->p += 2;
            char* close_tag = parse_name(xp);
            if (close_tag == NULL) {
                xml_free(node);
                return NULL;
            }
            skip_ws(xp);
            int matches = (strcmp(close_tag, node->tag) == 0 && *xp->p == '>');
            free(close_tag);
            if (!matches) {
                xp->error = 1;
                xml_free(node);
                return NULL;
            }
            xp->p++;
            return node;
        }

        XmlNode* child = parse_element(xp, depth + 1);
        if (child == NULL) {
            xml_free(node);
            return NULL;
        }
        *child_tail = child;
        child_tail = &child->next_sibling;
    }
}

XmlNode* xml_parse_string(const char* src)
{
    if (src == NULL) return NULL;

    // Skip optional UTF-8 BOM
    if ((unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) {
        src += 3;
    }

    XmlParser xp = {.p = src, .error = 0};
    if (!skip_misc(&xp)) return NULL;
    if (*xp.p != '<') return NULL;

    XmlNode* root = parse_element(&xp, 0);
    if (root == NULL || xp.error) {
        xml_free(root);
        return NULL;
    }

    if (!skip_misc(&xp) || *xp.p != '\0') {
        xml_free(root);
        return NULL;
    }
    return root;
}

XmlNode* xml_parse_file(const char* path)
{
    if (path == NULL || path[0] == '\0') return NULL;

    FILE* fp = fopen(path, "rb");
    if (fp == NULL) return NULL;

    size_t cap = 4096;
    size_t len = 0;
    char* buf = (char*)malloc(cap);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }

    for (;;) {
        if (len + 1 >= cap) {
            if (cap >= XML_MAX_FILE_BYTES) {
                free(buf);
                fclose(fp);
                return NULL;
            }
            size_t next_cap = cap * 2;
            if (next_cap > XML_MAX_FILE_BYTES) next_cap = XML_MAX_FILE_BYTES;
            char* grown = (char*)realloc(buf, next_cap);
            if (grown == NULL) {
                free(buf);
                fclose(fp);
                return NULL;
            }
            buf = grown;
            cap = next_cap;
        }
        size_t n = fread(buf + len, 1, cap - len - 1, fp);
        len += n;
        if (n == 0) {
            if (ferror(fp)) {
                free(buf);
                fclose(fp);
                return NULL;
            }
            break;
        }
    }
    fclose(fp);

    // Reject embedded NUL bytes (corrupt/binary file).
    if (memchr(buf, '\0', len) != NULL) {
        free(buf);
        return NULL;
    }
    buf[len] = '\0';

    XmlNode* root = xml_parse_string(buf);
    free(buf);
    return root;
}

void xml_free(XmlNode* node)
{
    while (node != NULL) {
        XmlNode* next = node->next_sibling;
        xml_free(node->first_child);
        XmlAttr* attr = node->attrs;
        while (attr != NULL) {
            XmlAttr* next_attr = attr->next;
            free(attr->name);
            free(attr->value);
            free(attr);
            attr = next_attr;
        }
        free(node->tag);
        free(node->text);
        free(node);
        node = next;
    }
}

const char* xml_attr(const XmlNode* node, const char* name)
{
    if (node == NULL || name == NULL) return NULL;
    for (const XmlAttr* a = node->attrs; a != NULL; a = a->next) {
        if (strcmp(a->name, name) == 0) return a->value;
    }
    return NULL;
}

int xml_attr_int(const XmlNode* node, const char* name, int default_value)
{
    const char* raw = xml_attr(node, name);
    if (raw == NULL || raw[0] == '\0') return default_value;

    char* end = NULL;
    errno = 0;
    long val = strtol(raw, &end, 10);
    if (errno == ERANGE || end == raw || *end != '\0' || val < INT_MIN || val > INT_MAX) {
        return default_value;
    }
    return (int)val;
}

const XmlNode* xml_find_child(const XmlNode* parent, const char* tag)
{
    if (parent == NULL || tag == NULL) return NULL;
    for (const XmlNode* c = parent->first_child; c != NULL; c = c->next_sibling) {
        if (strcmp(c->tag, tag) == 0) return c;
    }
    return NULL;
}

const XmlNode* xml_next_sibling(const XmlNode* node, const char* tag)
{
    if (node == NULL || tag == NULL) return NULL;
    for (const XmlNode* s = node->next_sibling; s != NULL; s = s->next_sibling) {
        if (strcmp(s->tag, tag) == 0) return s;
    }
    return NULL;
}

const char* xml_child_text(const XmlNode* parent, const char* tag)
{
    const XmlNode* child = xml_find_child(parent, tag);
    return (child != NULL) ? child->text : NULL;
}

int xml_count_children(const XmlNode* parent, const char* tag)
{
    int count = 0;
    for (const XmlNode* c = xml_find_child(parent, tag); c != NULL; c = xml_next_sibling(c, tag)) {
        count++;
    }
    return count;
}

void xml_write_escaped(FILE* fp, const char* s)
{
    if (!fp || !s) return;
    for (const char* p = s; *p != '\0'; p++) {
        switch (*p) {
        case '&':
            fputs("&amp;", fp);
            break;
        case '<':
            fputs("&lt;", fp);
            break;
        case '>':
            fputs("&gt;", fp);
            break;
        case '"':
            fputs("&quot;", fp);
            break;
        case '\'':
            fputs("&apos;", fp);
            break;
        default:
            fputc(*p, fp);
            break;
        }
    }
}
