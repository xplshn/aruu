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
/* one character of utf-8 at a time, decoded by libutf */
#include <string.h>

#include "roff.h"

static int
charlen(const char *s)
{
  Rune r;

  return *s ? chartorune(&r, s) : 0;
}

int
utf8read(char **s, char *d)
{
  int n;

  /* most characters are one byte, and this is asked of every one */
  if ((unsigned char)**s < 0x80) {
    n    = **s != '\0';
    d[0] = **s;
    d[n] = '\0';
    *s += n;
    return n;
  }
  n = charlen(*s);
  memcpy(d, *s, n);
  d[n] = '\0';
  *s += n;
  return n;
}

int
utf8next(char *s, int (*next)(void))
{
  int c = next();
  int n = 0;

  if (c < 0)
    return 0;
  s[n++] = c;
  if (c < 0x80) {
    s[n] = '\0';
    return c ? n : 0;
  }
  while (!fullrune(s, n) && (c = next()) >= 0)
    s[n++] = c;
  s[n] = '\0';
  return c ? n : 0;
}

int
utf8one(const char *s)
{
  return !s[charlen(s)];
}
