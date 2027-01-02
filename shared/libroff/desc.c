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
/* the description of a device, and the fonts beside it */
#include <string.h>

#include "roff.h"

int dev_res;
int dev_uwid;
int dev_hor;
int dev_vert;
int dev_cell;

static void
skipline(FILE *fp)
{
  int c;

  do {
    c = getc(fp);
  } while (c != '\n' && c != EOF);
}

int
desc_read(const char *dir, const char *dev, char (*fonts)[FNLEN], int max, int *count)
{
  static const struct {
    const char *name;
    int        *value;
  } numbers[] = {
      {"res", &dev_res},
      {"unitwidth", &dev_uwid},
      {"hor", &dev_hor},
      {"vert", &dev_vert},
      {"cell", &dev_cell},
  };
  char   path[PATHLEN];
  char   tok[128];
  FILE  *desc;
  size_t i;
  int    f, n;

  if (snprintf(path, sizeof(path), "%s/dev%s/DESC", dir, dev) >= (int)sizeof(path))
    return -1;
  if (!(desc = fopen(path, "r")))
    return -1;
  dev_cell = 0;
  while (fscanf(desc, "%127s", tok) == 1 && strcmp(tok, "charset")) {
    if (tok[0] == '#') {
      skipline(desc);
      continue;
    }
    if (!strcmp(tok, "fonts") && !fonts) {
      skipline(desc);
      continue;
    }
    if (!strcmp(tok, "fonts")) {
      if (fscanf(desc, "%d", &n) != 1 || n < 0 || n >= max)
        eprintf("%s: a wrong number of fonts\n", path);
      for (f = 0; f < n; f++)
        if (fscanf(desc, "%63s", fonts[f + 1]) != 1)
          eprintf("%s: a font name is missing\n", path);
      *count = n + 1;
      continue;
    }
    if (!strcmp(tok, "sizes")) {
      while (fscanf(desc, "%127s", tok) == 1 && strcmp(tok, "0"))
        ;
      continue;
    }
    for (i = 0; i < LEN(numbers); i++)
      if (!strcmp(numbers[i].name, tok))
        break;
    if (i == LEN(numbers))
      skipline(desc);
    else if (fscanf(desc, "%d", numbers[i].value) != 1)
      eprintf("%s: %s is not a number\n", path, tok);
  }
  efshut(desc, path);
  /* every measure is divided by, and a point has to be some units */
  if (dev_res < 72 || dev_uwid <= 0 || dev_hor <= 0 || dev_vert <= 0)
    eprintf("%s: res of 72 or more, unitwidth, hor and vert are needed\n", path);
  return 0;
}

struct font *
font_opendev(const char *dir, const char *dev, const char *name)
{
  char path[PATHLEN];
  int  n;

  if (strchr(name, '/'))
    n = snprintf(path, sizeof(path), "%s", name);
  else
    n = snprintf(path, sizeof(path), "%s/dev%s/%s", dir, dev, name);
  return n < (int)sizeof(path) ? font_open(path) : NULL;
}
