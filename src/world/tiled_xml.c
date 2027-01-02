#include "tiled_xml.h"
#include "cJSON.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// First the XML becomes a tree: {"n": its name, "a": {its attributes}, "t": its text, "c": [what is in it]}

#define DEEPEST 64

typedef struct { const char* at; int depth; bool bad; } Xml;

static bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static void skip_space(Xml* x) { while (space(*x->at)) x->at++; }
static bool starts(const char* text, const char* with) { return strncmp(text, with, strlen(with)) == 0; }

static size_t put_utf8(char* out, unsigned long c) {
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xC0 | c >> 6); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { out[0] = (char)(0xE0 | c >> 12); out[1] = (char)(0x80 | (c >> 6 & 63)); out[2] = (char)(0x80 | (c & 63)); return 3; }
    if (c > 0x10FFFF) c = '?';
    if (c == '?') { out[0] = '?'; return 1; }
    out[0] = (char)(0xF0 | c >> 18); out[1] = (char)(0x80 | (c >> 12 & 63)); out[2] = (char)(0x80 | (c >> 6 & 63)); out[3] = (char)(0x80 | (c & 63));
    return 4;
}

// A copy with &lt; and the like as what they stand for, which is never longer
static char* plain(const char* from, size_t length) {
    static const struct { const char* name; char c; } NAMES[] = {{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};
    char* out = malloc(length + 1);
    if (!out) return NULL;
    size_t n = 0;
    for (size_t i = 0; i < length;) {
        size_t used = 0;
        for (size_t k = 0; from[i] == '&' && k < sizeof(NAMES) / sizeof(NAMES[0]); k++)
            if (length - i >= strlen(NAMES[k].name) && starts(from + i, NAMES[k].name)) { out[n++] = NAMES[k].c; used = strlen(NAMES[k].name); break; }
        if (!used && length - i > 3 && from[i] == '&' && from[i + 1] == '#') {
            const bool hex = from[i + 2] == 'x';
            char* end;
            const unsigned long c = strtoul(from + i + (hex ? 3 : 2), &end, hex ? 16 : 10);
            if (*end == ';' && c > 0 && end < from + length) { n += put_utf8(out + n, c); used = (size_t)(end + 1 - (from + i)); }
        }
        if (!used) { out[n++] = from[i]; used = 1; }
        i += used;
    }
    out[n] = '\0';
    return out;
}

static char* read_name(Xml* x) {
    const char* from = x->at;
    while (*x->at && !space(*x->at) && !strchr("=/><\"'", *x->at)) x->at++;
    if (x->at == from) { x->bad = true; return NULL; }
    return plain(from, (size_t)(x->at - from));
}

// Comments, <?xml ...?> and <!DOCTYPE ...>
static bool skip_other(Xml* x) {
    const char* end = starts(x->at, "<!--") ? "-->" : starts(x->at, "<?") ? "?>" : starts(x->at, "<!") && !starts(x->at, "<![CDATA[") ? ">" : NULL;
    if (!end) return false;
    const char* to = strstr(x->at, end);
    if (!to) { x->bad = true; x->at += strlen(x->at); return true; }
    x->at = to + strlen(end);
    return true;
}

static void add_text(cJSON* node, const char* from, size_t length, bool raw) {
    size_t i = 0;
    while (i < length && space(from[i])) i++;
    if (i == length) return;
    char* text = raw ? malloc(length + 1) : plain(from, length);
    if (!text) return;
    if (raw) { memcpy(text, from, length); text[length] = '\0'; }
    if (cJSON_HasObjectItem(node, "t")) cJSON_ReplaceItemInObjectCaseSensitive(node, "t", cJSON_CreateString(text));
    else cJSON_AddStringToObject(node, "t", text);
    free(text);
}

static cJSON* read_element(Xml* x) {   // at its <
    if (*x->at != '<' || x->depth >= DEEPEST) { x->bad = true; return NULL; }
    x->at++;
    x->depth++;
    cJSON* node = cJSON_CreateObject();
    char* name = read_name(x);
    cJSON_AddStringToObject(node, "n", name ? name : "");
    cJSON* attributes = cJSON_AddObjectToObject(node, "a");
    for (;;) {
        skip_space(x);
        if (x->bad || !*x->at || *x->at == '>' || *x->at == '/') break;
        char* key = read_name(x);
        skip_space(x);
        if (key && *x->at == '=') {
            x->at++;
            skip_space(x);
            const char quote = *x->at;
            const char* end = quote == '"' || quote == '\'' ? strchr(x->at + 1, quote) : NULL;
            if (end) {
                char* value = plain(x->at + 1, (size_t)(end - x->at - 1));
                cJSON_AddStringToObject(attributes, key, value ? value : "");
                free(value);
                x->at = end + 1;
            } else x->bad = true;
        } else x->bad = true;
        free(key);
    }
    if (*x->at == '/' && x->at[1] == '>') { x->at += 2; goto done; }
    if (*x->at != '>') { x->bad = true; goto done; }
    x->at++;
    cJSON* inside = cJSON_AddArrayToObject(node, "c");
    while (!x->bad) {
        const char* next = strchr(x->at, '<');
        if (!next) { x->bad = true; break; }
        add_text(node, x->at, (size_t)(next - x->at), false);
        x->at = next;
        if (starts(x->at, "</")) {
            x->at += 2;
            char* end = read_name(x);
            skip_space(x);
            if (!end || !name || strcmp(end, name) != 0 || *x->at != '>') x->bad = true;
            else x->at++;
            free(end);
            break;
        }
        if (starts(x->at, "<![CDATA[")) {
            const char* to = strstr(x->at, "]]>");
            if (!to) { x->bad = true; break; }
            add_text(node, x->at + 9, (size_t)(to - x->at - 9), true);
            x->at = to + 3;
            continue;
        }
        if (skip_other(x)) continue;
        cJSON* child = read_element(x);
        if (child) cJSON_AddItemToArray(inside, child);
    }
done:
    free(name);
    x->depth--;
    return node;
}

// ── From the tree to Tiled's JSON ─────────────────────────────────────────────

static const char* name_of(const cJSON* node) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(node, "n")); }
static const char* text_of(const cJSON* node) { const char* t = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(node, "t")); return t ? t : ""; }
static bool is(const cJSON* node, const char* name) { const char* n = name_of(node); return n && strcmp(n, name) == 0; }
static const char* attribute(const cJSON* node, const char* name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(node, "a"), name));
}

#define EACH(child, node) const cJSON* child; cJSON_ArrayForEach(child, cJSON_GetObjectItemCaseSensitive(node, "c"))

static cJSON* list_in(cJSON* object, const char* name) {
    cJSON* list = cJSON_GetObjectItemCaseSensitive(object, name);
    return list ? list : cJSON_AddArrayToObject(object, name);
}

// Its attributes: numbers as numbers, and the two that are yes or no as that
static cJSON* with_attributes(const cJSON* node) {
    static const char* const NUMBERS[] = {"width", "height", "tilewidth", "tileheight", "firstgid", "tilecount", "columns", "spacing", "margin", "id", "x", "y",
                                          "gid", "offsetx", "offsety", "opacity", "rotation", "tileid", "duration", "nextobjectid", "nextlayerid", NULL};
    cJSON* out = cJSON_CreateObject();
    const cJSON* a;
    cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(node, "a")) {
        bool number = false;
        for (int i = 0; NUMBERS[i]; i++) number = number || strcmp(a->string, NUMBERS[i]) == 0;
        if (strcmp(a->string, "visible") == 0 || strcmp(a->string, "infinite") == 0) cJSON_AddBoolToObject(out, a->string, strcmp(a->valuestring, "0") != 0);
        else if (number) cJSON_AddNumberToObject(out, a->string, strtod(a->valuestring, NULL));
        else cJSON_AddStringToObject(out, a->string, a->valuestring);
    }
    return out;
}

static void add_properties(cJSON* to, const cJSON* node) {
    EACH(child, node) {
        if (!is(child, "properties")) continue;
        cJSON* list = list_in(to, "properties");
        EACH(p, child) {
            const char* name = attribute(p, "name");
            const char* type = attribute(p, "type");
            const char* value = attribute(p, "value");
            if (!name) continue;
            if (!type) type = "string";
            if (!value) value = text_of(p);   // one with several lines
            cJSON* out = cJSON_CreateObject();
            cJSON_AddStringToObject(out, "name", name);
            cJSON_AddStringToObject(out, "type", type);
            if (strcmp(type, "bool") == 0) cJSON_AddBoolToObject(out, "value", strcmp(value, "true") == 0);
            else if (strcmp(type, "int") == 0 || strcmp(type, "float") == 0 || strcmp(type, "object") == 0) cJSON_AddNumberToObject(out, "value", strtod(value, NULL));
            else cJSON_AddStringToObject(out, "value", value);
            cJSON_AddItemToArray(list, out);
        }
    }
}

static cJSON* tileset(const cJSON* node) {
    cJSON* out = with_attributes(node);
    add_properties(out, node);
    EACH(child, node) {
        if (is(child, "image") && attribute(child, "source")) cJSON_AddStringToObject(out, "image", attribute(child, "source"));
        if (!is(child, "tile")) continue;
        cJSON* tile = with_attributes(child);
        add_properties(tile, child);
        EACH(part, child) {
            if (!is(part, "animation")) continue;
            cJSON* frames = list_in(tile, "animation");
            EACH(frame, part) if (is(frame, "frame")) cJSON_AddItemToArray(frames, with_attributes(frame));
        }
        cJSON_AddItemToArray(list_in(out, "tiles"), tile);
    }
    return out;
}

// The numbers of a layer or of one chunk of it
static void add_data(cJSON* to, const cJSON* node, const char* encoding) {
    if (encoding && strcmp(encoding, "base64") == 0) { cJSON_AddStringToObject(to, "data", text_of(node)); return; }
    cJSON* data = cJSON_AddArrayToObject(to, "data");
    if (encoding) {
        for (const char* c = text_of(node); *c;) {
            char* end;
            const double v = strtod(c, &end);
            if (end == c) { c++; continue; }
            cJSON_AddItemToArray(data, cJSON_CreateNumber(v));
            c = end;
        }
    } else {
        EACH(tile, node) if (is(tile, "tile")) cJSON_AddItemToArray(data, cJSON_CreateNumber(attribute(tile, "gid") ? strtod(attribute(tile, "gid"), NULL) : 0));
    }
}

static void add_layers(cJSON* to, const cJSON* node) {
    cJSON* layers = list_in(to, "layers");
    EACH(child, node) {
        const char* type = is(child, "layer") ? "tilelayer" : is(child, "objectgroup") ? "objectgroup" : is(child, "group") ? "group" : NULL;
        if (!type) continue;
        cJSON* layer = with_attributes(child);
        cJSON_DeleteItemFromObjectCaseSensitive(layer, "type");
        cJSON_AddStringToObject(layer, "type", type);
        add_properties(layer, child);
        if (is(child, "group")) add_layers(layer, child);
        EACH(part, child) {
            if (is(part, "object")) {
                cJSON* object = with_attributes(part);
                add_properties(object, part);
                EACH(shape, part) if (is(shape, "point") || is(shape, "ellipse")) cJSON_AddTrueToObject(object, name_of(shape));
                cJSON_AddItemToArray(list_in(layer, "objects"), object);
            }
            if (!is(part, "data")) continue;
            const char* encoding = attribute(part, "encoding");
            if (encoding) cJSON_AddStringToObject(layer, "encoding", encoding);
            if (attribute(part, "compression")) cJSON_AddStringToObject(layer, "compression", attribute(part, "compression"));
            bool chunks = false;
            EACH(chunk, part) {
                if (!is(chunk, "chunk")) continue;
                chunks = true;
                cJSON* c = with_attributes(chunk);
                add_data(c, chunk, encoding);
                cJSON_AddItemToArray(list_in(layer, "chunks"), c);
            }
            if (!chunks) add_data(layer, part, encoding);
        }
        cJSON_AddItemToArray(layers, layer);
    }
}

cJSON* opx_tiled_from_xml(const char* text) {
    Xml x = {.at = text};
    if (starts(x.at, "\xEF\xBB\xBF")) x.at += 3;
    do skip_space(&x); while (skip_other(&x));
    cJSON* tree = read_element(&x);
    cJSON* out = NULL;
    if (!x.bad && is(tree, "tileset")) out = tileset(tree);
    if (!x.bad && is(tree, "map")) {
        out = with_attributes(tree);
        add_properties(out, tree);
        EACH(child, tree) if (is(child, "tileset")) cJSON_AddItemToArray(list_in(out, "tilesets"), tileset(child));
        add_layers(out, tree);
    }
    cJSON_Delete(tree);
    return out;
}
