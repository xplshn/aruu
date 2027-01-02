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
/* the fonts of the device the input was formatted for, by the position they are mounted at */
#include <stdlib.h>
#include <string.h>

#include "post.h"

static const char   *dev_dir, *dev_name;
static struct font **fonts;
static int           nfonts;

void
dev_open(const char *dir, const char *device)
{
  dev_dir  = dir;
  dev_name = estrdup(device);
  if (desc_read(dir, device, NULL, 0, NULL))
    eprintf("cannot open the device %s of %s\n", device, dir);
}

struct font *
dev_fontopen(const char *name)
{
  return font_opendev(dev_dir, dev_name, name);
}

struct font *
dev_mount(int position, const char *name)
{
  struct font *fn;

  if (!dev_name)
    eprintf("the input mounts a font before x init says which device it is for\n");
  if (position < 0 || position > 0xffff || !(fn = dev_fontopen(name))) {
    post_failed("cannot mount the font %s at %d\n", name, position);
    return NULL;
  }
  if (position >= nfonts) {
    fonts  = erecallocarray(fonts, nfonts, position + 16, sizeof(fonts[0]));
    nfonts = position + 16;
  }
  /* one mounted over the font in use is in use from here on */
  if (fonts[position]) {
    if (at.font == fonts[position])
      at.font = fn;
    font_close(fonts[position]);
  }
  return fonts[position] = fn;
}

struct font *
dev_font(int position)
{
  return position >= 0 && position < nfonts ? fonts[position] : NULL;
}

void
dev_close(void)
{
  int i;

  for (i = 0; i < nfonts; i++)
    if (fonts[i])
      font_close(fonts[i]);
  free(fonts);
  fonts  = NULL;
  nfonts = 0;
}
