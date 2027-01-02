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
/* reading input: the operands, what they include, and the macros expanded in them */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "eqn.h"

// how deep arguments and included files may nest, and how many macros may be expanded
// before more of the input is read. past either, a definition or a file uses itself: a
// definition which ends in its own name never nests, as its text is read before the next
enum { SRC_DEPTH = 512, SRC_EXPANSIONS = 100000 };

struct esrc {
  struct esrc *prev;
  FILE        *fp;  // an included file, else
  char        *buf; // the text of a macro or an argument
  size_t       pos;
  int         *back; // pushed back
  int          nback, backcap;
  char       **args; // of a macro call
  int          nargs, call;
};

static struct esrc  base; // the operands
static struct esrc *esrc = &base;
static int          depth;
static int          expanded; // macros, since the operands were read

static char      **operands;
static const char *fname = "<stdin>";
static FILE       *file;
static int         lineno = 1;
static int         fresh;

int eqn_errors;

static char       **macros;
static int          nmacros, macrocap;
static struct dict *macrodict;

void
eqn_error(const char *fmt, ...)
{
  va_list ap;
  fprintf(stderr, "eqn: %s:%d: ", fname, lineno);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  eqn_errors = 1;
}

void
src_init(char **files)
{
  operands  = files;
  macrodict = dict_make(1024, 1);
  if (!*operands)
    file = stdin;
}

// the next byte of the operands, one file after another
static int
operand_next(void)
{
  int c;
  for (;;) {
    if (!file) {
      if (!*operands)
        return EOF;
      fname  = *operands++;
      lineno = 1;
      fresh  = 1;
      file   = !strcmp(fname, "-") ? stdin : fopen(fname, "r");
      if (!file) {
        eqn_error("cannot open");
        continue;
      }
    }
    if ((c = getc(file)) != EOF)
      break;
    if (ferror(file))
      eqn_error("cannot read");
    if (!*operands)
      return EOF;
    if (file != stdin)
      fclose(file);
    file = NULL;
  }
  if (c == '\n')
    lineno++;
  expanded = 0;
  return c;
}

const char *
src_newfile(void)
{
  int was = fresh;
  fresh   = 0;
  return was ? fname : NULL;
}

static struct esrc *
src_push(void)
{
  struct esrc *next = ecalloc(1, sizeof(*next));
  if (depth >= SRC_DEPTH)
    eprintf("%s:%d: a macro or a file includes itself\n", fname, lineno);
  next->prev = esrc;
  esrc       = next;
  depth++;
  return next;
}

static void
src_pop(void)
{
  struct esrc *done = esrc;
  int          i;
  for (i = 0; i < done->nargs; i++)
    free(done->args[i]);
  if (done->fp)
    fclose(done->fp);
  free(done->args);
  free(done->buf);
  free(done->back);
  esrc = done->prev;
  depth--;
  free(done);
}

int
src_next(void)
{
  int c;
  for (;;) {
    if (esrc->nback)
      return esrc->back[--esrc->nback];
    if (esrc == &base)
      return operand_next();
    if (esrc->fp) {
      if ((c = getc(esrc->fp)) != EOF)
        return c;
      if (ferror(esrc->fp))
        eqn_error("cannot read an included file");
    } else if (esrc->buf[esrc->pos]) {
      return (unsigned char)esrc->buf[esrc->pos++];
    }
    src_pop();
  }
}

void
src_back(int c)
{
  if (c <= 0)
    return;
  if (esrc->nback == esrc->backcap) {
    esrc->backcap = esrc->backcap ? 2 * esrc->backcap : 128;
    esrc->back    = ereallocarray(esrc->back, esrc->backcap, sizeof(*esrc->back));
  }
  esrc->back[esrc->nback++] = c;
}

void
src_string(const char *s)
{
  char *text      = estrdup(s);
  src_push()->buf = text;
}

void
src_include(const char *path)
{
  FILE *fp = fopen(path, "r");
  if (!fp) {
    eqn_error("cannot open %s", path);
    return;
  }
  src_push()->fp = fp;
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

void
src_define(const char *name, const char *def)
{
  int i = dict_get(macrodict, (char *)name);
  if (i < 0) {
    if (nmacros == macrocap) {
      macrocap = macrocap ? 2 * macrocap : 128;
      macros   = ereallocarray(macros, macrocap, sizeof(*macros));
    }
    i         = nmacros++;
    macros[i] = NULL;
    dict_put(macrodict, (char *)name, i);
  }
  free(macros[i]);
  macros[i] = estrdup(def);
}

int
src_defined(const char *name)
{
  return *name && dict_get(macrodict, (char *)name) >= 0;
}

void
src_expand(const char *name, char *const *args, int nargs)
{
  struct esrc *next;
  int          i = dict_get(macrodict, (char *)name), j;
  if (i < 0)
    return;
  if (++expanded > SRC_EXPANSIONS)
    eprintf("%s:%d: the definition of %s uses itself\n", fname, lineno, name);
  next       = src_push();
  next->buf  = estrdup(macros[i]);
  next->call = 1;
  if (!nargs)
    return;
  next->args  = ecalloc(nargs, sizeof(*next->args));
  next->nargs = nargs;
  for (j = 0; j < nargs; j++)
    next->args[j] = estrdup(args[j]);
}

int
src_arg(int i)
{
  struct esrc *call = esrc;
  if (!call->call)
    return -1;
  if (i <= call->nargs)
    src_string(call->args[i - 1]);
  return 0;
}

int
src_top(void)
{
  return esrc == &base;
}

void
src_done(void)
{
  int i;
  while (esrc != &base)
    src_pop();
  free(base.back);
  for (i = 0; i < nmacros; i++)
    free(macros[i]);
  free(macros);
  dict_free(macrodict);
}
