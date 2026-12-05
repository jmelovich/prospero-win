/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "pw_vdf.h"
#include <stdint.h>
#include <string.h>
#include <strings.h>

typedef struct Parser {
    const char *at, *end;
    PwVdfDoc *doc;
} Parser;

static void *take(PwVdfDoc *doc, size_t size, size_t align)
{
    size_t start = (doc->arena_used + align - 1) & ~(align - 1);
    if (start > doc->arena_size || doc->arena_size - start < size) return NULL;
    doc->arena_used = start + size;
    return doc->arena + start;
}

static void skip_space(Parser *p)
{
    for (;;) {
        while (p->at < p->end && (*p->at == ' ' || *p->at == '\t' || *p->at == '\r' || *p->at == '\n')) p->at++;
        if (p->end - p->at >= 2 && p->at[0] == '/' && p->at[1] == '/') {
            while (p->at < p->end && *p->at != '\n') p->at++;
            continue;
        }
        return;
    }
}

/* A quoted or bare token, copied into the arena. NULL at '{', '}' or the end, or on an error (*bad set). */
static const char *token(Parser *p, int *bad)
{
    skip_space(p);
    if (p->at >= p->end || *p->at == '{' || *p->at == '}') return NULL;
    const char *start;
    size_t length = 0;
    char *out;
    if (*p->at == '"') {
        start = ++p->at;
        const char *scan = start;
        while (scan < p->end && *scan != '"') {
            if (*scan == '\\' && scan + 1 < p->end) scan++;
            scan++, length++;
        }
        if (scan >= p->end) { *bad = 1; return NULL; }
        if (!(out = take(p->doc, length + 1, 1))) { *bad = 1; return NULL; }
        size_t n = 0;
        while (p->at < scan) {
            char c = *p->at++;
            if (c == '\\' && p->at < scan) {
                c = *p->at++;
                c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
            }
            out[n++] = c;
        }
        out[n] = 0;
        p->at = scan + 1;
        return out;
    }
    start = p->at;
    while (p->at < p->end && *p->at != ' ' && *p->at != '\t' && *p->at != '\r' && *p->at != '\n' &&
           *p->at != '{' && *p->at != '}' && *p->at != '"')
        p->at++;
    length = (size_t)(p->at - start);
    if (!(out = take(p->doc, length + 1, 1))) { *bad = 1; return NULL; }
    memcpy(out, start, length);
    out[length] = 0;
    return out;
}

static int block(Parser *p, PwVdf *parent, int depth)
{
    PwVdf **tail = &parent->child;
    if (depth > 32) return -1;
    for (;;) {
        int bad = 0;
        skip_space(p);
        if (p->at >= p->end) return depth ? -1 : 0;
        if (*p->at == '}') {
            if (!depth) return -1;
            p->at++;
            return 0;
        }
        const char *key = token(p, &bad);
        if (bad || !key) return -1;
        PwVdf *node = take(p->doc, sizeof(PwVdf), _Alignof(PwVdf));
        if (!node) return -1;
        memset(node, 0, sizeof(*node));
        node->key = key;
        skip_space(p);
        if (p->at < p->end && *p->at == '{') {
            p->at++;
            if (block(p, node, depth + 1) != 0) return -1;
        } else {
            node->value = token(p, &bad);
            if (bad || !node->value) return -1;
            /* a conditional like [$WIN32] after a value is ignored */
            skip_space(p);
            if (p->at < p->end && *p->at == '[') {
                while (p->at < p->end && *p->at != ']') p->at++;
                if (p->at < p->end) p->at++;
            }
        }
        *tail = node;
        tail = &node->next;
    }
}

int pw_vdf_parse(PwVdfDoc *doc, const char *text, size_t length, char *arena, size_t arena_size)
{
    memset(doc, 0, sizeof(*doc));
    doc->arena = arena;
    doc->arena_size = arena_size;
    Parser p = {text, text + length, doc};
    /* a UTF-8 byte-order mark */
    if (length >= 3 && (uint8_t)text[0] == 0xef && (uint8_t)text[1] == 0xbb && (uint8_t)text[2] == 0xbf) p.at += 3;
    doc->root = take(doc, sizeof(PwVdf), _Alignof(PwVdf));
    if (!doc->root) return -1;
    memset(doc->root, 0, sizeof(*doc->root));
    doc->root->key = "";
    if (block(&p, doc->root, 0) != 0) { doc->root = NULL; return -1; }
    return 0;
}

PwVdf *pw_vdf_find(const PwVdf *b, const char *key)
{
    for (PwVdf *n = b ? b->child : NULL; n; n = n->next)
        if (!strcasecmp(n->key, key)) return n;
    return NULL;
}

PwVdf *pw_vdf_next_same(const PwVdf *node)
{
    for (PwVdf *n = node ? node->next : NULL; n; n = n->next)
        if (!strcasecmp(n->key, node->key)) return n;
    return NULL;
}

const char *pw_vdf_get(const PwVdf *b, const char *key, const char *fallback)
{
    PwVdf *n = pw_vdf_find(b, key);
    return n && n->value ? n->value : fallback;
}
