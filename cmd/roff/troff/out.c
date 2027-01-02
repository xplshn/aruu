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
/* generating troff output */
#include "troff.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int out_nl = 1;

/* output troff code; newlines may appear only at the end of s */
static void
out_out(char *s, va_list ap)
{
  out_nl = strchr(s, '\n') != NULL;
  vfprintf(stdout, s, ap);
}

/* output troff code; no preceding newline is necessary */
static void
outnn(char *s, ...)
{
  va_list ap;
  va_start(ap, s);
  out_out(s, ap);
  va_end(ap);
}

/* output troff cmd; should appear after a newline */
void
out(char *s, ...)
{
  va_list ap;
  if (!out_nl)
    outnn("\n");
  va_start(ap, s);
  out_out(s, ap);
  va_end(ap);
}

/* a command and its number. nearly all the output is these, so printf is passed by */
static void
out_num(int cmd, int n)
{
  char     s[16];
  char    *p = s + sizeof(s);
  unsigned v = n < 0 ? 0u - (unsigned)n : (unsigned)n;

  do
    *--p = '0' + v % 10;
  while (v /= 10);
  if (n < 0)
    *--p = '-';
  *--p   = cmd;
  out_nl = 0;
  fwrite(p, 1, s + sizeof(s) - p, stdout);
}

static int o_s = 10;
static int o_f = 1;
static int o_m = 0;

static void
out_ps(int n)
{
  if (o_s != n) {
    o_s = n;
    out("s%d\n", o_s);
  }
}

static void
out_ft(int n)
{
  if (n >= 0 && o_f != n) {
    o_f = n;
    out("f%d\n", o_f);
  }
}

static void
out_clr(int n)
{
  if (n >= 0 && o_m != n) {
    o_m = n;
    out("m%s\n", clr_str(o_m));
  }
}

static int
tok_num(char **s, int scale)
{
  while (**s == ' ' || **s == '\t')
    (*s)++;
  return eval_up(s, scale);
}

static int
tok_numpt(char **s, int scale, int *i)
{
  char *o;
  while (**s == ' ' || **s == '\t')
    (*s)++;
  o  = *s;
  *i = eval_up(s, scale);
  return o == *s ? 1 : 0;
}

static void
out_draw(char *s)
{
  int c = *s++;
  out("D%c", c);
  switch (tolower(c)) {
    case 'l':
      outnn(" %d", tok_num(&s, 'm'));
      outnn(" %d", tok_num(&s, 'v'));
      outnn(" ."); /* dpost requires this */
      break;
#if FEATURE_TROFF_LINE_WIDTH
    case 't':
#endif
    case 'c':
      outnn(" %d", tok_num(&s, 'm'));
      break;
    case 'e':
      outnn(" %d", tok_num(&s, 'm'));
      outnn(" %d", tok_num(&s, 'v'));
      break;
    case 'a':
      outnn(" %d", tok_num(&s, 'm'));
      outnn(" %d", tok_num(&s, 'v'));
      outnn(" %d", tok_num(&s, 'm'));
      outnn(" %d", tok_num(&s, 'v'));
      break;
    case '~':
    case 'p':
      while (*s) {
        int h, v;
        if (tok_numpt(&s, 'm', &h) || tok_numpt(&s, 'v', &v)) {
          outnn(" ");
          while (*s && *s != ' ')
            outnn("%c", *s++);
        } else {
          outnn(" %d", h);
          outnn(" %d", v);
        }
      }
      break;
  }
  outnn("\n");
}

static void
outg(char *c, int fn, int sz)
{
  int ofn = o_f;
  int osz = o_s;
  out_ft(fn);
  out_ps(sz);
  if (utf8one(c)) {
    /* a character of one byte needs no newline after it */
    putchar('c');
    fputs(c, stdout);
    out_nl = c[0] && c[1];
    if (out_nl)
      putchar('\n');
  } else
    out("C%s\n", c[0] == c_ec && c[1] == '(' ? c + 2 : c);
  out_ft(ofn);
  out_ps(osz);
}

static void
outc(char *c)
{
  struct glyph *g  = dev_glyph(c, o_f);
  struct font  *fn = dev_font(o_f);
  int           cwid, bwid;
  if (!g)
    return;
  cwid = font_gwid(g->font, dev_font(o_f), o_s, g->wid);
  bwid = font_wid(g->font, o_s, g->wid);
  if (font_mapped(g->font, c))
    c = g->name;
  if (font_getcs(fn))
    out_num('h', (cwid - bwid) / 2);
  outg(c, dev_fontpos(g->font), font_zoom(g->font, o_s));
  if (font_getbd(fn)) {
    out_num('h', font_getbd(fn) - 1);
    outg(c, dev_fontpos(g->font), font_zoom(g->font, o_s));
    out_num('h', -font_getbd(fn) + 1);
  }
  if (font_getcs(fn))
    out_num('h', -(cwid - bwid) / 2);
  out_num('h', cwid);
}

void
out_x(char *s)
{
  out("x X %s\n", s);
}

void
out_line(char *s)
{
  char *c;
  int   t;
  while ((t = escread(&s, &c)) >= 0) {
    if (!t) {
      if (c[0] == c_ni || (c[0] == '\\' && c[1] == '\\')) {
        c[0] = c[1];
        c[1] = '\0';
      }
      if (c[0] == '\t' || c[0] == '' || c_hymark(c))
        continue;
      outc(cmap_map(c));
      continue;
    }
    switch (t) {
      case 'D':
        out_draw(c);
        break;
      case 'f':
        out_ft(dev_pos(c));
        break;
      case 'h':
        out_num('h', eval(c, 'm'));
        break;
      case 'm':
        out_clr(clr_get(c));
        break;
      case 's':
        out_ps(eval(c, 0));
        break;
      case 'v':
        out_num('v', eval(c, 'v'));
        break;
      case 'X':
        out_x(c);
        break;
      case 'H':
      case 'S':
        out("x %c %d\n", t, eval(c, 0));
        break;
    }
  }
}
