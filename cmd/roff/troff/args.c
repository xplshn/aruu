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
/* reading the arguments of requests and macros */
#include "troff.h"
#include <stdlib.h>
#include <string.h>

/* skip everything until the end of line */
void
args_skipline(void)
{
  int c;
  do {
    c = cp_next();
  } while (c >= 0 && c != '\n');
}

/* read a string argument of a macro */
static char *
read_string(void)
{
  struct sbuf sbuf;
  int         c;
  int         empty;
  sbuf_init(&sbuf);
  cp_copymode(1);
  while ((c = cp_next()) == ' ')
    ;
  empty = c <= 0 || c == '\n';
  if (c == '"')
    c = cp_next();
  while (c > 0 && c != '\n') {
    if (c != c_ni)
      sbuf_add(&sbuf, c);
    c = cp_next();
  }
  if (c >= 0)
    cp_back(c);
  cp_copymode(0);
  if (empty) {
    sbuf_done(&sbuf);
    return NULL;
  }
  return sbuf_out(&sbuf);
}

/* read a space separated macro argument; if two, read at most two characters */
char *
args_readname(int two)
{
  struct sbuf sbuf;
  int         c = cp_next();
  int         i = 0;
  sbuf_init(&sbuf);
  while (c == ' ' || c == '\t' || c == c_ni)
    c = cp_next();
  if (c == ROFF_MARKC)
    two = 0;
  while (c > 0 && c != ' ' && c != '\t' && c != '\n') {
    if (c != c_ni) {
      // two characters, which may be more than two bytes
      if (two && i == 2 && (c & 0xc0) != 0x80)
        break;
      i += (c & 0xc0) != 0x80;
      sbuf_add(&sbuf, c);
    }
    c = cp_next();
  }
  if (c >= 0)
    cp_back(c);
  return sbuf_out(&sbuf);
}

/* read a single macro argument */
static int
macroarg(struct sbuf *sbuf, int brk, int (*next)(void), void (*back)(int))
{
  int quoted = 0;
  int c;
  c = next();
  while (c == ' ')
    c = next();
  if (c == '\n' || c == brk)
    back(c);
  if (c < 0 || c == '\n' || c == brk)
    return 1;
  if (c == '"') {
    quoted = 1;
    c      = next();
  }
  while (c >= 0 && c != '\n' && (quoted || c != brk)) {
    if (!quoted && c == ' ')
      break;
    if (quoted && c == '"') {
      c = next();
      if (c != '"')
        break;
    }
    if (c == c_ec) {
      sbuf_add(sbuf, c);
      c = next();
    }
    sbuf_add(sbuf, c);
    c = next();
  }
  sbuf_add(sbuf, 0);
  if (c >= 0)
    back(c);
  return 0;
}

/* split the arguments in sbuf, after calling one of mkargs_*() */
void
args_split(struct sbuf *sbuf, char **args)
{
  char *s = sbuf_buf(sbuf);
  char *e = s + sbuf_len(sbuf);
  int   n = 0;
  while (n < NARGS && s && s < e) {
    args[n++] = s;
    if ((s = memchr(s, '\0', e - s)))
      s++;
  }
}

/* read macro arguments; free the returned pointer when done */
char *
tr_args(char **args, int brk, int (*next)(void), void (*back)(int))
{
  struct sbuf sbuf;
  sbuf_init(&sbuf);
  while (!macroarg(&sbuf, brk, next, back))
    ;
  args_split(&sbuf, args);
  return sbuf_out(&sbuf);
}

/* read regular macro arguments */
void
args_macro(struct sbuf *sbuf)
{
  cp_copymode(1);
  while (!macroarg(sbuf, -1, cp_next, cp_back))
    ;
  args_skipline();
  cp_copymode(0);
}

/* read request arguments; trims tabs too */
void
args_words(struct sbuf *sbuf)
{
  int n = 0;
  int c;
  c = cp_next();
  while (n < NARGS) {
    int ok = 0;
    while (c == ' ' || c == '\t')
      c = cp_next();
    while (c >= 0 && c != '\n' && c != ' ' && c != '\t') {
      if (c != c_ni)
        sbuf_add(sbuf, c);
      c  = cp_next();
      ok = 1;
    }
    if (ok) {
      n++;
      sbuf_add(sbuf, 0);
    }
    if (c == '\n')
      cp_back(c);
    if (c < 0 || c == '\n')
      break;
  }
  args_skipline();
}

/* read arguments for .ds and .char */
void
args_string(struct sbuf *sbuf)
{
  char *s = args_readname(0);
  sbuf_append(sbuf, s);
  sbuf_add(sbuf, 0);
  free(s);
  s = read_string();
  if (s) {
    sbuf_append(sbuf, s);
    sbuf_add(sbuf, 0);
    free(s);
  }
  args_skipline();
}

/* read arguments for .ochar */
void
args_ochar(struct sbuf *sbuf)
{
  char *s = args_readname(0);
  sbuf_append(sbuf, s);
  sbuf_add(sbuf, 0);
  free(s);
  args_string(sbuf);
}

/* read arguments for .nr */
void
args_name(struct sbuf *sbuf)
{
  char *s = args_readname(0);
  sbuf_append(sbuf, s);
  sbuf_add(sbuf, 0);
  free(s);
  args_words(sbuf);
}

/* do not read any arguments; for .if, .ie and .el */
void
args_none(struct sbuf *sbuf)
{
  (void)sbuf;
}

/* read the whole line for .tm */
static void
copyrest(struct sbuf *sbuf, int skip)
{
  int c;
  cp_copymode(1);
  c = cp_next();
  while (skip && c == ' ')
    c = cp_next();
  while (c >= 0 && c != '\n') {
    if (c != c_ni)
      sbuf_add(sbuf, c);
    c = cp_next();
  }
  cp_copymode(0);
}

void
args_line(struct sbuf *sbuf)
{
  copyrest(sbuf, 1);
}

/* the rest of a line with the blanks it begins with */
void
args_rest(struct sbuf *sbuf)
{
  copyrest(sbuf, 0);
}
