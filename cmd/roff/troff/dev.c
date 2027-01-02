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
/* output device */
#include "troff.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char dev_dir[PATHLEN]; /* device directory */
static char dev_dev[PATHLEN]; /* output device name */
/* mounted fonts */
static char         fn_name[NFONTS][FNLEN]; /* font names */
static struct font *fn_font[NFONTS];        /* font structs */
static int          fn_n;                   /* number of device fonts */

/* .fspecial request */
static int fn_special[NFONTS][NFONTSPCL]; /* .fspecial fonts */

#if FEATURE_TROFF_FTR
// the names .ftr says stand for another font
static char ftr_from[NFONTS][FNLEN];
static char ftr_to[NFONTS][FNLEN];

static char *
translated(char *id)
{
  int i;
  for (i = 0; i < NFONTS; i++)
    if (ftr_from[i][0] && !strcmp(ftr_from[i], id))
      return ftr_to[i];
  return id;
}

// .ftr name [font]: name means font from here on, itself again without one
void
tr_ftr(char **args)
{
  int i, at = -1;
  if (!args[1])
    return;
  for (i = 0; i < NFONTS; i++) {
    if (!strcmp(ftr_from[i], args[1])) {
      at = i;
      break;
    }
    if (at < 0 && !ftr_from[i][0])
      at = i;
  }
  if (at < 0) {
    weprintf("more than %d font names stand for others\n", NFONTS);
    return;
  }
  snprintf(ftr_from[at], sizeof(ftr_from[at]), "%s", args[2] ? args[1] : "");
  snprintf(ftr_to[at], sizeof(ftr_to[at]), "%s", args[2] ? args[2] : "");
}
#else
static char *
translated(char *id)
{
  return id;
}
#endif

/* find a position for the given font */
static int
dev_position(char *id)
{
  int i;
  for (i = 1; i < NFONTS; i++) /* already mounted */
    if (!strcmp(fn_name[i], id))
      return i;
  for (i = 1; i < NFONTS; i++) /* the first empty position */
    if (!fn_font[i])
      return i;
  return 0; /* no room left */
}

int
dev_mnt(int pos, char *id, char *name)
{
  struct font *fn;
  if (pos >= NFONTS)
    return -1;
  name = translated(name);
  fn   = font_opendev(dev_dir, dev_dev, name);
  if (!fn)
    return -1;
  if (pos < 0)
    pos = dev_position(id);
  if (fn_font[pos])
    font_close(fn_font[pos]);
  if (fn_name[pos] != name) /* ignore if fn_name[pos] is passed */
    snprintf(fn_name[pos], sizeof(fn_name[pos]), "%s", id);
  fn_font[pos] = fn;
  out("x font %d %s\n", pos, name);
  return pos;
}

static void
dev_prologue(void)
{
  out("x T %s\n", dev_dev);
  out("x res %d %d %d\n", dev_res, dev_hor, dev_vert);
  out("x init\n");
}

int
dev_open(char *dir, char *dev)
{
  int i;

  snprintf(dev_dir, sizeof(dev_dir), "%s", dir);
  snprintf(dev_dev, sizeof(dev_dev), "%s", dev);
  if (desc_read(dir, dev, fn_name, NFONTS, &fn_n) < 0)
    return 1;
  dev_prologue();
  for (i = 0; i < fn_n; i++) {
    if (*fn_name[i] && dev_mnt(i, fn_name[i], fn_name[i]) < 0) {
      weprintf("font %s is missing\n", fn_name[i]);
      return 1;
    }
  }
  return 0;
}

static void
dev_epilogue(void)
{
  out("x trailer\n");
  out("x stop\n");
}

void
dev_close(void)
{
  int i;
  dev_epilogue();
  for (i = 0; i < NFONTS; i++) {
    if (fn_font[i])
      font_close(fn_font[i]);
    fn_font[i] = NULL;
  }
}

/* glyph handling functions */

static struct glyph *
dev_find(char *c, int fn, int byid)
{
  struct glyph *(*find)(struct font *fn, char *name);
  struct glyph *g;
  int           i;
  find = byid ? font_glyph : font_find;
  if ((g = find(fn_font[fn], c)))
    return g;
  for (i = 0; i < NELEM(fn_special[fn]) && fn_special[fn][i] > 0; i++)
    if ((g = find(dev_font(fn_special[fn][i]), c)))
      return g;
  for (i = 0; i < NFONTS; i++)
    if (fn_font[i] && font_special(fn_font[i]))
      if ((g = find(fn_font[i], c)))
        return g;
  return NULL;
}

struct glyph *
dev_glyph(char *c, int fn)
{
  if ((c[0] == c_ec || c[0] == c_ni) && c[1] == c_ec)
    c++;
  if (c[0] == c_ec && c[1] == '(')
    c += 2;
  c = cmap_map(c);
  if (!strncmp("GID=", c, 4))
    return dev_find(c + 4, fn, 1);
  return dev_find(c, fn, 0);
}

/* return the mounted position of a font */
int
dev_pos(char *id)
{
  int i;
  if (isdigit(id[0])) {
    int num = atoi(id);
    if (num < 0 || num >= NFONTS || !fn_font[num]) {
      weprintf("bad font position %s\n", id);
      return -1;
    }
    return num;
  }
  id = translated(id);
  for (i = 1; i < NFONTS; i++)
    if (!strcmp(fn_name[i], id))
      return i;
  if (!strcmp(fn_name[0], id))
    return 0;
  return dev_mnt(0, id, id);
}

/* return the mounted position of a font struct */
int
dev_fontpos(struct font *fn)
{
  int i;
  for (i = 0; i < NFONTS; i++)
    if (fn_font[i] == fn)
      return i;
  return 0;
}

/* return the font struct at pos */
struct font *
dev_font(int pos)
{
  return pos >= 0 && pos < NFONTS ? fn_font[pos] : NULL;
}

#if FEATURE_TROFF_FONT_SPECIAL
void
tr_fspecial(char **args)
{
  int fn  = args[1] ? dev_pos(args[1]) : 0;
  int cnt = 0;
  int i;
  if (fn <= 0)
    return;
  for (i = 2; i < NARGS && args[i]; i++) {
    int spcl = dev_pos(args[i]);
    if (spcl > 0 && cnt == NFONTSPCL)
      tr_full("special fonts of one font", NFONTSPCL);
    if (spcl > 0)
      fn_special[fn][cnt++] = spcl;
  }
  if (cnt < NELEM(fn_special[fn]))
    fn_special[fn][cnt] = 0;
}
#endif
