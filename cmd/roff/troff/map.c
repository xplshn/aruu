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
/* mapping register/macro names to indices */
#include "troff.h"
#include <stdio.h>
#include <string.h>

/* register, macro, or environments names */
static struct dict *mapdict;

static void
map_init(void)
{
#define REG_NAME(id, name) name,
  static char *const own[] = {ROFF_REGS(REG_NAME)};
#undef REG_NAME
  size_t i;

  mapdict = dict_make(1);
  for (i = 0; i < LEN(own); i++)
    dict_put(mapdict, own[i], 0);
}

/* map register names to [0..NREGS] */
int
map(char *s)
{
  int i;
  if (!s[0])
    return 0;
  if (s[0] == '.' && s[1] && !s[2]) /* ".x" is mapped to 'x' */
    return (unsigned char)s[1];
  if (!mapdict)
    map_init();
  i = dict_idx(mapdict, s);
  if (i < 0) {
    dict_put(mapdict, s, 0);
    i = dict_idx(mapdict, s);
    if (MAPBEG + i >= NREGS)
      eprintf("increase NREGS\n");
  }
  return MAPBEG + i;
}

int
map_req(char *s)
{
  char name[2 * UTFmax + 1];
  int  len = 0, chars = 0;
  if (!n_short || s[0] == ROFF_MARKC)
    return map(s);
  while (s[len] && len < 2 * UTFmax && (chars < 2 || (s[len] & 0xc0) == 0x80)) {
    chars += (s[len] & 0xc0) != 0x80;
    name[len] = s[len];
    len++;
  }
  name[len] = '\0';
  return map(name);
}

/* return the name mapped to id; returns a static buffer */
char *
map_name(int id)
{
  static char map_buf[NMLEN];
  if (id >= MAPBEG) {
    if (!mapdict)
      map_init();
    return dict_key(mapdict, id - MAPBEG);
  }
  map_buf[0] = '.';
  map_buf[1] = id;
  map_buf[2] = '\0';
  return map_buf;
}

void
map_done(void)
{
  if (mapdict)
    dict_free(mapdict);
}
