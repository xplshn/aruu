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
/* sets of integers by integer, each ended by -1 */
#include <stdlib.h>

#include "roff.h"

enum { KEY_STEP = 1 << 10, KEY_MAX = 1 << 20, SET_MIN = 8 };

struct iset {
  int **set;
  int  *sz;
  int  *len;
  int   cnt;
};

static void
iset_extend(struct iset *iset, int cnt)
{
  iset->set = erecallocarray(iset->set, iset->cnt, cnt, sizeof(iset->set[0]));
  iset->sz  = erecallocarray(iset->sz, iset->cnt, cnt, sizeof(iset->sz[0]));
  iset->len = erecallocarray(iset->len, iset->cnt, cnt, sizeof(iset->len[0]));
  iset->cnt = cnt;
}

struct iset *
iset_make(void)
{
  struct iset *iset = ecalloc(1, sizeof(*iset));

  iset_extend(iset, KEY_STEP);
  return iset;
}

void
iset_free(struct iset *iset)
{
  int i;

  for (i = 0; i < iset->cnt; i++)
    free(iset->set[i]);
  free(iset->set);
  free(iset->len);
  free(iset->sz);
  free(iset);
}

int *
iset_get(struct iset *iset, int key)
{
  return key >= 0 && key < iset->cnt ? iset->set[key] : NULL;
}

int
iset_len(struct iset *iset, int key)
{
  return key >= 0 && key < iset->cnt ? iset->len[key] : 0;
}

void
iset_put(struct iset *iset, int key, int ent)
{
  if (key < 0 || key >= KEY_MAX)
    eprintf("a set of key %d is out of range\n", key);
  if (key >= iset->cnt)
    iset_extend(iset, (key / KEY_STEP + 1) * KEY_STEP);
  if (iset->len[key] + 1 >= iset->sz[key]) {
    iset->sz[key]  = iset->sz[key] ? iset->sz[key] * 2 : SET_MIN;
    iset->set[key] = ereallocarray(iset->set[key], iset->sz[key], sizeof(iset->set[key][0]));
  }
  iset->set[key][iset->len[key]++] = ent;
  iset->set[key][iset->len[key]]   = -1;
}

int
iset_has(struct iset *iset, int key, int ent)
{
  int i;

  for (i = 0; i < iset_len(iset, key); i++)
    if (iset->set[key][i] == ent)
      return 1;
  return 0;
}
