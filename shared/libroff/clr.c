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
/* colours by name or by #rgb */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "roff.h"

static const struct {
  const char *name;
  int         value;
} colors[] = {
    {"black", CLR_RGB(0, 0, 0)},
    {"red", CLR_RGB(0xff, 0, 0)},
    {"green", CLR_RGB(0, 0xff, 0)},
    {"yellow", CLR_RGB(0xff, 0xff, 0)},
    {"blue", CLR_RGB(0, 0, 0xff)},
    {"magenta", CLR_RGB(0xff, 0, 0xff)},
    {"cyan", CLR_RGB(0, 0xff, 0xff)},
    {"white", CLR_RGB(0xff, 0xff, 0xff)},
};

char *
clr_str(int c)
{
  static char buf[32];

  if (!c)
    return "0";
  snprintf(buf, sizeof(buf), "#%02x%02x%02x", CLR_R(c), CLR_G(c), CLR_B(c));
  return buf;
}

/* a component of one or two hex digits */
static int
component(const char *s, int len)
{
  int n = 0;
  int i;

  for (i = 0; i < len; i++)
    if (isxdigit((unsigned char)s[i]))
      n = n * 16 + hexval((unsigned char)s[i]);
  return len == 1 ? n * 255 / 15 : n;
}

int
clr_get(const char *s)
{
  size_t len = strlen(s);
  size_t i;

  if (s[0] == '#') {
    switch (len) {
      case 7:
        return CLR_RGB(component(s + 1, 2), component(s + 3, 2), component(s + 5, 2));
      case 4:
        return CLR_RGB(component(s + 1, 1), component(s + 2, 1), component(s + 3, 1));
      case 3: /* a grey */
        return CLR_RGB(component(s + 1, 2), component(s + 1, 2), component(s + 1, 2));
      case 2:
        return CLR_RGB(component(s + 1, 1), component(s + 1, 1), component(s + 1, 1));
    }
  }
  if (isdigit((unsigned char)s[0]) && atoi(s) < (int)LEN(colors))
    return colors[atoi(s)].value;
  for (i = 0; i < LEN(colors); i++)
    if (!strcmp(colors[i].name, s))
      return colors[i].value;
  return 0;
}

int
clr_known(const char *s)
{
  size_t i;

  for (i = 0; i < LEN(colors) && strcmp(colors[i].name, s); i++)
    ;
  return i < LEN(colors) || *s == '#' || (isdigit((unsigned char)*s) && atoi(s) < (int)LEN(colors));
}
