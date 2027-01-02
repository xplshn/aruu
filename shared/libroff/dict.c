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

enum { DICT_MIN = 1024, PREF_HASH = 0x3ff };

struct dict {
  int   *head;
  int   *next;
  char **key;
  int   *val;
  int    size;
  int    n;
  int    tabsz;   /* of the hash table */
  int    dupkeys; /* the keys are copies */
};

static void
dict_extend(struct dict *d, int size)
{
  d->next = erecallocarray(d->next, d->size, size, sizeof(d->next[0]));
  d->key  = erecallocarray(d->key, d->size, size, sizeof(d->key[0]));
  d->val  = erecallocarray(d->val, d->size, size, sizeof(d->val[0]));
  d->size = size;
}

struct dict *
dict_make(int tabsz, int dupkeys)
{
  struct dict *d = ecalloc(1, sizeof(*d));

  d->n       = 1;
  d->head    = ecalloc(tabsz, sizeof(d->head[0]));
  d->tabsz   = tabsz;
  d->dupkeys = dupkeys;
  dict_extend(d, DICT_MIN);
  return d;
}

void
dict_free(struct dict *d)
{
  int i;

  for (i = 0; d->dupkeys && i < d->n; i++)
    free(d->key[i]);
  free(d->head);
  free(d->next);
  free(d->val);
  free(d->key);
  free(d);
}

static int
dict_hash(struct dict *d, const char *key)
{
  unsigned hash = (unsigned char)*key++;

  while (*key)
    hash = (hash << 5) + hash + (unsigned char)*key++;
  return hash % d->tabsz;
}

void
dict_put(struct dict *d, char *key, int val)
{
  int hash = dict_hash(d, key);
  int idx;

  if (d->n >= d->size)
    dict_extend(d, d->n + DICT_MIN);
  idx           = d->n++;
  d->key[idx]   = d->dupkeys ? estrdup(key) : key;
  d->val[idx]   = val;
  d->next[idx]  = d->head[hash];
  d->head[hash] = idx;
}

int
dict_idx(struct dict *d, char *key)
{
  int idx = d->head[dict_hash(d, key)];

  while (idx > 0 && strcmp(key, d->key[idx]))
    idx = d->next[idx];
  return idx > 0 ? idx : -1;
}

char *
dict_key(struct dict *d, int idx)
{
  return d->key[idx];
}

int
dict_get(struct dict *d, char *key)
{
  int idx = dict_idx(d, key);

  return idx >= 0 ? d->val[idx] : -1;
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
  pref_extend(d, DICT_MIN);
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
    pref_extend(d, d->n + DICT_MIN);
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
