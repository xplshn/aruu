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
/* the device the input was formatted for, and its mounted fonts */
#include <stdlib.h>
#include <string.h>

#include "post.h"

static char         dev_dir[PATHLEN];
static char         dev_dev[PATHLEN];
static char         fn_name[NFONTS][FNLEN];
static struct font *fn_font[NFONTS];

struct font *
dev_fontopen(char *name)
{
  return font_opendev(dev_dir, dev_dev, name);
}

int
dev_mnt(int pos, char *id, char *name)
{
  struct font *fn;

  if (pos < 0 || pos >= NFONTS || !(fn = dev_fontopen(name))) {
    post_failed("cannot mount the font %s at %d\n", name, pos);
    return -1;
  }
  if (fn_font[pos])
    font_close(fn_font[pos]);
  if (fn_name[pos] != name)
    snprintf(fn_name[pos], sizeof(fn_name[pos]), "%s", id);
  fn_font[pos] = fn;
  return pos;
}

int
dev_open(const char *dir, const char *dev)
{
  int count;

  snprintf(dev_dir, sizeof(dev_dir), "%s", dir);
  snprintf(dev_dev, sizeof(dev_dev), "%s", dev);
  return desc_read(dir, dev, fn_name, NFONTS, &count);
}

void
dev_close(void)
{
  int i;

  for (i = 0; i < NFONTS; i++) {
    if (fn_font[i])
      font_close(fn_font[i]);
    fn_font[i] = NULL;
  }
}

struct glyph *
dev_glyph(char *c, int fn)
{
  if (!dev_font(fn))
    return NULL;
  if (!strncmp("GID=", c, 4))
    return font_glyph(fn_font[fn], c + 4);
  return font_find(fn_font[fn], c);
}

struct font *
dev_font(int pos)
{
  return pos >= 0 && pos < NFONTS ? fn_font[pos] : NULL;
}

int
dev_fontid(struct font *fn)
{
  int i;

  for (i = 0; i < NFONTS; i++)
    if (fn_font[i] == fn)
      return i;
  return 0;
}
