#ifndef TINY_XML_H
#define TINY_XML_H

// Minimal, self-contained XML DOM parser for PNB's fixed-schema data files (data/teams.xml, Season save files and
// the Hall of Fame), and the one escaping their writers share. Zero third-party dependencies so Linux, Windows,
// and WebAssembly share identical parsing and error handling.

#include <stdio.h>

typedef struct XmlAttr {
    char* name;
    char* value;
    struct XmlAttr* next;
} XmlAttr;

typedef struct XmlNode {
    char* tag;
    char* text;
    XmlAttr* attrs;
    struct XmlNode* first_child;
    struct XmlNode* next_sibling;
} XmlNode;

// Parse an XML document from a NUL-terminated UTF-8 string or a file path.
// Returns the root element on success, or NULL on I/O, allocation, or syntax error.
XmlNode* xml_parse_string(const char* src);
XmlNode* xml_parse_file(const char* path);

// Free an element subtree (safe to pass NULL).
void xml_free(XmlNode* node);

// Query helpers (all NULL-safe).
const char* xml_attr(const XmlNode* node, const char* name);
int xml_attr_int(const XmlNode* node, const char* name, int default_value);
const XmlNode* xml_find_child(const XmlNode* parent, const char* tag);
const XmlNode* xml_next_sibling(const XmlNode* node, const char* tag);
const char* xml_child_text(const XmlNode* parent, const char* tag);
int xml_count_children(const XmlNode* parent, const char* tag);

// Write `s` as attribute or text content, with &, <, >, " and ' escaped (NULL-safe).
void xml_write_escaped(FILE* fp, const char* s);

#endif /* TINY_XML_H */
