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
/* strings which grow */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "roff.h"

enum { SBUF_MIN = 512 };

/* room for n more bytes and a terminator */
static void
sbuf_grow(struct sbuf *sb, int n)
{
  int sz = sb->sz ? sb->sz : SBUF_MIN;

  if (sb->n + n < sb->sz)
    return;
  while (sb->n + n >= sz)
    sz *= 2;
  sb->s  = erealloc(sb->s, sz);
  sb->sz = sz;
}

void
sbuf_init(struct sbuf *sb)
{
  memset(sb, 0, sizeof(*sb));
  sbuf_grow(sb, 0);
}

void
sbuf_done(struct sbuf *sb)
{
  free(sb->s);
}

struct sbuf *
sbuf_make(void)
{
  struct sbuf *sb = emalloc(sizeof(*sb));

  sbuf_init(sb);
  return sb;
}

void
sbuf_free(struct sbuf *sb)
{
  sbuf_done(sb);
  free(sb);
}

char *
sbuf_take(struct sbuf *sb)
{
  char *s = sbuf_buf(sb);

  free(sb);
  return s;
}

char *
sbuf_out(struct sbuf *sb)
{
  char *s = sbuf_buf(sb);

  memset(sb, 0, sizeof(*sb));
  return s;
}

char *
sbuf_buf(struct sbuf *sb)
{
  sbuf_grow(sb, 0);
  sb->s[sb->n] = '\0';
  return sb->s;
}

void
sbuf_add(struct sbuf *sb, int c)
{
  sbuf_grow(sb, 1);
  sb->s[sb->n++] = c;
}

void
sbuf_mem(struct sbuf *sb, const char *s, int len)
{
  sbuf_grow(sb, len);
  memcpy(sb->s + sb->n, s, len);
  sb->n += len;
}

void
sbuf_append(struct sbuf *sb, const char *s)
{
  sbuf_mem(sb, s, strlen(s));
}

void
sbuf_vprintf(struct sbuf *sb, const char *fmt, va_list ap)
{
  va_list again;
  int     room, len;

  sbuf_grow(sb, 0);
  room = sb->sz - sb->n;
  va_copy(again, ap);
  len = vsnprintf(sb->s + sb->n, room, fmt, ap);
  if (len >= room) {
    sbuf_grow(sb, len);
    vsnprintf(sb->s + sb->n, len + 1, fmt, again);
  }
  va_end(again);
  sb->n += len;
}

void
sbuf_printf(struct sbuf *sb, const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  sbuf_vprintf(sb, fmt, ap);
  va_end(ap);
}

void
sbuf_cut(struct sbuf *sb, int n)
{
  if (sb->n > n)
    sb->n = n;
}

int
sbuf_len(struct sbuf *sb)
{
  return sb->n;
}

int
sbuf_empty(struct sbuf *sb)
{
  return !sb->n;
}
