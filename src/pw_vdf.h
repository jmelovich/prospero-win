/* SPDX-License-Identifier: LGPL-2.1-or-later */
#ifndef PW_VDF_H
#define PW_VDF_H
/*
 * Valve's text KeyValues ("VDF"), as Steam writes controller configurations:
 * quoted or bare tokens, { } blocks, // comments. Keys repeat (a config has
 * many "group" blocks and many "binding" lines), so a block keeps its
 * children in order. Parsed into one arena; nothing is freed separately.
 */
#include <stddef.h>

typedef struct PwVdf PwVdf;
struct PwVdf {
    const char *key;
    const char *value;   /* NULL for a block */
    PwVdf *child;        /* first child of a block */
    PwVdf *next;         /* next sibling */
};

typedef struct PwVdfDoc {
    PwVdf *root;         /* a block holding the top-level pairs */
    char *arena;
    size_t arena_size, arena_used;
} PwVdfDoc;

/* Parses text (not changed). Returns 0, or -1 for malformed text or a document
 * larger than the arena (arena_size bytes, owned by the caller). */
int pw_vdf_parse(PwVdfDoc *doc, const char *text, size_t length, char *arena, size_t arena_size);
/* The first child of block named key (case-insensitive), or NULL. */
PwVdf *pw_vdf_find(const PwVdf *block, const char *key);
/* The next sibling after node with the same key, or NULL. */
PwVdf *pw_vdf_next_same(const PwVdf *node);
/* A child's value, or fallback. */
const char *pw_vdf_get(const PwVdf *block, const char *key, const char *fallback);
#endif
