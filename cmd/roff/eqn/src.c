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
/* reading input */
#include "eqn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NARGS   10  /* number of arguments */
#define NMACROS 512 /* number of macros */
#define NSRCDEP 512 /* maximum esrc_depth */

/* eqn input stream */
struct esrc {
  struct esrc *prev;         /* previous buffer */
  char        *buf;          /* input buffer; NULL for stdin */
  int          pos;          /* current position in buf */
  int          unbuf[LNLEN]; /* push-back buffer */
  int          uncnt;
  char        *args[NARGS]; /* macro arguments */
  int          call;        /* is a macro call */
};

static struct esrc  esrc_stdin; /* the default input stream */
static struct esrc *esrc   = &esrc_stdin;
static int          lineno = 1; /* current line number */
static int          esrc_depth; /* the length of esrc chain */

/* push buf in the input stream; this is a macro call if args is not NULL */
static void
src_push(char *buf, char **args)
{
  struct esrc *next;
  int          i;
  if (esrc_depth > NSRCDEP)
    eprintf("macro recursion limit reached\n");
  next       = ecalloc(1, sizeof(*next));
  next->prev = esrc;
  next->buf  = estrdup(buf);
  next->call = args != NULL;
  if (args)
    for (i = 0; i < NARGS; i++)
      next->args[i] = args[i] ? estrdup(args[i]) : NULL;
  esrc = next;
  esrc_depth++;
}

/* back to the previous esrc buffer */
static void
src_pop(void)
{
  struct esrc *prev = esrc->prev;
  int          i;
  if (prev) {
    for (i = 0; i < NARGS; i++)
      free(esrc->args[i]);
    free(esrc->buf);
    free(esrc);
    esrc = prev;
    esrc_depth--;
  }
}

static int
src_stdin(void)
{
  int c = fgetc(stdin);
  if (c == '\n')
    lineno++;
  return c;
}

/* read the next character */
int
src_next(void)
{
  while (1) {
    if (esrc->uncnt)
      return esrc->unbuf[--esrc->uncnt];
    if (!esrc->prev)
      return src_stdin();
    if (esrc->buf[esrc->pos])
      return (unsigned char)esrc->buf[esrc->pos++];
    src_pop();
  }
  return 0;
}

/* push back c */
void
src_back(int c)
{
  if (c > 0)
    esrc->unbuf[esrc->uncnt++] = c;
}

int
src_lineget(void)
{
  return lineno;
}

void
src_lineset(int n)
{
  lineno = n;
}

/* eqn macros */
struct macro {
  char  name[NMLEN];
  char *def;
};
static struct macro macros[NMACROS];
static int          nmacros;

static int
src_findmacro(char *name)
{
  int i;
  for (i = 0; i < nmacros; i++)
    if (!strcmp(macros[i].name, name))
      return i;
  return -1;
}

/* return nonzero if name is a macro */
int
src_macro(char *name)
{
  return src_findmacro(name) >= 0;
}

/* define a macro */
void
src_define(char *name, char *def)
{
  int idx = src_findmacro(name);
  if (idx < 0 && nmacros == NMACROS)
    eprintf("more than %d definitions\n", NMACROS);
  if (idx < 0)
    idx = nmacros++;
  estrlcpy(macros[idx].name, name, sizeof(macros[idx].name));
  free(macros[idx].def);
  macros[idx].def = estrdup(def);
}

void
src_done(void)
{
  int i;
  for (i = 0; i < nmacros; i++)
    free(macros[i].def);
}

/* expand macro */
int
src_expand(char *name, char **args)
{
  int i = src_findmacro(name);
  if (i >= 0)
    src_push(macros[i].def, args);
  return i < 0;
}

/* expand argument */
int
src_arg(int i)
{
  int call = esrc->call;
  if (call && esrc->args[i - 1])
    src_push(esrc->args[i - 1], NULL);
  return call ? 0 : 1;
}

/* return one if not reading macros and their arguments */
int
src_top(void)
{
  return !esrc->prev;
}
