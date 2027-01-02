/*
 * Copyright (C) 2012-2026 Ali Gholami Rudi <ali at rudi dot ir> et al.
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
/* integers by string, and by the prefix of one */
#include <stdlib.h>
#include <string.h>

#include "roff.h"

enum { DICT_MIN = 256, PREF_STEP = 1024, PREF_HASH = 0x3ff };

/* an entry. they are numbered from 1 in the order the keys came, and 0 ends a chain */
struct entry {
  char    *key;
  unsigned hash;
  int      val;
  int      next;
};

struct dict {
  struct entry *e;
  int          *head;
  unsigned      mask; /* of the hash table, which has one bucket for each entry it has room for */
  int           n, size;
  int           dupkeys; /* the keys are copies */
};

static void
dict_grow(struct dict *d, int size)
{
  int i;

  d->e    = ereallocarray(d->e, size, sizeof(d->e[0]));
  d->size = size;
  d->mask = size - 1;
  free(d->head);
  d->head = ecalloc(size, sizeof(d->head[0]));
  for (i = 1; i < d->n; i++) {
    d->e[i].next                    = d->head[d->e[i].hash & d->mask];
    d->head[d->e[i].hash & d->mask] = i;
  }
}

struct dict *
dict_make(int dupkeys)
{
  struct dict *d = ecalloc(1, sizeof(*d));

  d->n       = 1;
  d->dupkeys = dupkeys;
  dict_grow(d, DICT_MIN);
  return d;
}

void
dict_free(struct dict *d)
{
  int i;

  for (i = 1; d->dupkeys && i < d->n; i++)
    free(d->e[i].key);
  free(d->head);
  free(d->e);
  free(d);
}

/* fnv-1a */
static unsigned
dict_hash(const char *key)
{
  unsigned hash = 2166136261u;

  while (*key)
    hash = (hash ^ (unsigned char)*key++) * 16777619u;
  return hash;
}

static int
dict_find(const struct dict *d, const char *key, unsigned hash)
{
  int i = d->head[hash & d->mask];

  while (i && (d->e[i].hash != hash || strcmp(key, d->e[i].key)))
    i = d->e[i].next;
  return i;
}

void
dict_put(struct dict *d, char *key, int val)
{
  unsigned hash = dict_hash(key);
  int      i    = dict_find(d, key, hash);

  if (i) {
    d->e[i].val = val;
    return;
  }
  if (d->n == d->size)
    dict_grow(d, d->size * 2);
  i                       = d->n++;
  d->e[i].key             = d->dupkeys ? estrdup(key) : key;
  d->e[i].hash            = hash;
  d->e[i].val             = val;
  d->e[i].next            = d->head[hash & d->mask];
  d->head[hash & d->mask] = i;
}

int
dict_idx(struct dict *d, char *key)
{
  int i = d->n > 1 ? dict_find(d, key, dict_hash(key)) : 0;

  return i ? i : -1;
}

char *
dict_key(struct dict *d, int idx)
{
  return d->e[idx].key;
}

int
dict_get(struct dict *d, char *key)
{
  int i = dict_idx(d, key);

  return i >= 0 ? d->e[i].val : -1;
}

struct pref {
  struct iset *map;
  char       **key;
  int         *val;
  int          size;
  int          n;
};

static void
pref_extend(struct pref *d, int size)
{
  d->key  = erecallocarray(d->key, d->size, size, sizeof(d->key[0]));
  d->val  = erecallocarray(d->val, d->size, size, sizeof(d->val[0]));
  d->size = size;
}

struct pref *
pref_make(void)
{
  struct pref *d = ecalloc(1, sizeof(*d));

  d->n   = 1;
  d->map = iset_make();
  pref_extend(d, PREF_STEP);
  return d;
}

void
pref_free(struct pref *d)
{
  free(d->val);
  free(d->key);
  iset_free(d->map);
  free(d);
}

static int
pref_hash(const char *key)
{
  return (((unsigned char)key[0] << 5) | (unsigned char)key[1]) % PREF_HASH;
}

void
pref_put(struct pref *d, char *key, int val)
{
  int idx;

  if (d->n >= d->size)
    pref_extend(d, d->n + PREF_STEP);
  idx         = d->n++;
  d->key[idx] = key;
  d->val[idx] = val;
  iset_put(d->map, pref_hash(key), idx);
}

/* the value of a key which starts key. *pos is -1 in the first call */
int
pref_prefix(struct pref *d, char *key, int *pos)
{
  int *r = iset_get(d->map, pref_hash(key));

  while (r && r[++*pos] >= 0) {
    int idx = r[*pos];

    if (!strncmp(d->key[idx], key, strlen(d->key[idx])))
      return d->val[idx];
  }
  return -1;
}
