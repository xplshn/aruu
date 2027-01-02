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
/* the conditions of .if and .ie */
#include "troff.h"
#include <ctype.h>
#include <string.h>

/* read into sbuf until stop; if stop is NULL, stop at whitespace */
static int
read_until(struct sbuf *sbuf, char *stop, int (*next)(void), void (*back)(int))
{
  char cs[GNLEN], cs2[ESCLEN];
  int  c;
  while ((c = next()) >= 0) {
    if (c == c_ni)
      continue;
    back(c);
    if (c == '\n')
      return 1;
    if (!stop && (c == ' ' || c == '\t'))
      return 0;
    charnext(cs, next, back);
    if (stop && !strcmp(stop, cs))
      return 0;
    charnext_str(cs2, cs);
    sbuf_append(sbuf, cs2);
  }
  return 1;
}

/* evaluate .if strcmp (i.e. 'str'str') */
static int
if_strcmp(int (*next)(void), void (*back)(int))
{
  char        delim[GNLEN];
  struct sbuf s1, s2;
  int         ret;
  charnext(delim, next, back);
  sbuf_init(&s1);
  sbuf_init(&s2);
  read_until(&s1, delim, next, back);
  read_until(&s2, delim, next, back);
  cp_reqbeg();
  ret = !strcmp(sbuf_buf(&s1), sbuf_buf(&s2));
  sbuf_done(&s1);
  sbuf_done(&s2);
  return ret;
}

/* the word after a condition, which names what it asks about */
#if FEATURE_TROFF_IF_DEFINED || FEATURE_TROFF_IF_COLOR_FONT
static void
if_name(char *s, size_t size, int (*next)(void), void (*back)(int))
{
  size_t n = 0;
  int    c = next();

  while (c == ' ' || c == '\t')
    c = next();
  while (c > 0 && c != ' ' && c != '\t' && c != '\n' && n + 1 < size) {
    s[n++] = c;
    c      = next();
  }
  if (c >= 0)
    back(c);
  s[n] = '\0';
}
#endif

/* the letters which begin a condition; any other character begins a comparison */
static const char conditions[] = "oetn"
#if FEATURE_TROFF_IF_DEFINED
                                 "cdrv"
#endif
#if FEATURE_TROFF_IF_COLOR_FONT
                                 "mFS"
#endif
    ;

/* evaluate .if condition letters */
static int
if_cond(int (*next)(void), void (*back)(int))
{
#if FEATURE_TROFF_IF_DEFINED || FEATURE_TROFF_IF_COLOR_FONT
  char name[GNLEN];
#endif
#if FEATURE_TROFF_IF_DEFINED
  char chr[GNLEN];
#endif
  int c = next();

  (void)back; /* only the conditions with a gate put a character back */
  switch (c) {
    case 'o':
      return n_pg % 2;
    case 'e':
      return !(n_pg % 2);
    case 't':
      return !dev_cell;
    case 'n':
      return !!dev_cell;
#if FEATURE_TROFF_IF_DEFINED
    case 'v': /* nothing else formats this */
      return 0;
    case 'c': /* the font has the character, or one of those searched for it does */
      do {
        c = next();
      } while (c == ' ' || c == '\t');
      back(c);
      if (charnext(chr, next, back) < 0)
        return 0;
      return dev_glyph(chr, n_f) != NULL;
#endif
  }
#if FEATURE_TROFF_IF_DEFINED || FEATURE_TROFF_IF_COLOR_FONT
  if_name(name, sizeof(name), next, back);
  if (!name[0])
    return 0;
  switch (c) {
#if FEATURE_TROFF_IF_DEFINED
    case 'd':
      return str_get(map_req(name)) || str_dget(map_req(name));
    case 'r':
      return num_has(map_req(name));
#endif
#if FEATURE_TROFF_IF_COLOR_FONT
    case 'm':
      return clr_known(name);
    case 'F':
      return dev_pos(name) >= 0;
#endif
  }
#endif
  return 0; /* S: there are no styles */
}

/* evaluate .if condition */
static int
if_eval(int (*next)(void), void (*back)(int))
{
  struct sbuf sbuf;
  int         ret;
  sbuf_init(&sbuf);
  read_until(&sbuf, NULL, next, back);
  ret = eval(sbuf_buf(&sbuf), '\0') > 0;
  sbuf_done(&sbuf);
  return ret;
}

static int
eval_if(int (*next)(void), void (*back)(int))
{
  int neg = 0;
  int ret;
  int c;
  do {
    c = next();
  } while (c == ' ' || c == '\t');
  if (c == '!') {
    neg = 1;
    c   = next();
  }
  back(c);
  if (c && strchr(conditions, c)) {
    ret = if_cond(next, back);
  } else if (c == ' ') {
    ret = 0;
  } else if (!isdigit(c) && !strchr("-+*/%<=>&:.|()", c)) {
    ret = if_strcmp(next, back);
  } else {
    ret = if_eval(next, back);
  }
  return ret != neg;
}

static int ie_cond[NIES]; /* .ie condition stack */
static int ie_depth;

void
tr_if(char **args)
{
  int c = eval_if(cp_next, cp_back);
  if (args[0][1] == 'i' && args[0][2] == 'e') { /* .ie command */
    if (ie_depth == NIES)
      tr_full("nested .ie", NIES);
    ie_cond[ie_depth++] = c;
  }
  cp_blk(!c);
}

void
tr_el(char **args)
{
  (void)args;
  cp_blk(ie_depth > 0 ? ie_cond[--ie_depth] : 1);
}
