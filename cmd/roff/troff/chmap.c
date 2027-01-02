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
/* characters: their translations, definitions and classes */
#include "troff.h"
#include <stdlib.h>
#include <string.h>

/* the characters a request names as a class */
struct cset {
  const char *what; /* for the message of a full one */
  int         n;
  char        c[NCHARS][GNLEN];
};

/* what ends a sentence, and what may stand after it without ending that */
static struct cset eos_sent = {"characters of .eos", 3, {".", "?", "!"}};
static struct cset eos_tran = {"characters of .eos", 5, {"'", "\"", ")", "]", "*"}};
/* \\- is a minus sign, which a line does not break after, else the flags of a program are split */
static struct cset hy_dash = {"characters of .hydash", 6, {"\\:", "-", "em", "en", "--", "hy"}};
static struct cset hy_stop = {"characters of .hystop", 1, {"\\%"}};

#if FEATURE_TROFF_SENTENCE_CHARS || FEATURE_TROFF_HYPHEN_TUNE
static void
cset_read(struct cset *set, char *s)
{
  set->n = 0;
  while (s && charread(&s, set->c[set->n]) >= 0)
    if (++set->n == NCHARS)
      tr_full(set->what, NCHARS - 1);
}
#endif

static int
cset_has(const struct cset *set, const char *c)
{
  int i;

  for (i = 0; i < set->n; i++)
    if (streq(set->c[i], c))
      return 1;
  return 0;
}

#if FEATURE_TROFF_SENTENCE_CHARS
void
tr_eos(char **args)
{
  cset_read(&eos_sent, args[1]);
  cset_read(&eos_tran, args[1] ? args[2] : NULL);
}
#endif

#if FEATURE_TROFF_HYPHEN_TUNE
void
tr_hydash(char **args)
{
  cset_read(&hy_dash, args[1]);
}

void
tr_hystop(char **args)
{
  cset_read(&hy_stop, args[1]);
}
#endif

int
c_eossent(char *s)
{
  return cset_has(&eos_sent, s);
}

int
c_eostran(char *s)
{
  return cset_has(&eos_tran, s);
}

int
c_hydash(char *s)
{
  return cset_has(&hy_dash, s);
}

int
c_hystop(char *s)
{
  return cset_has(&hy_stop, s);
}

int
c_hymark(char *s)
{
#if FEATURE_TROFF_BREAK_POINT
  if (streq(c_bp, s))
    return 1;
#endif
  return streq(c_hc, s);
}

/* character translation (.tr) */
static struct dict *cmap;                    /* character mapping */
static char         cmap_src[NCMAPS][GNLEN]; /* source character */
static char         cmap_dst[NCMAPS][GNLEN]; /* character mapping */
static int          cmap_n;                  /* number of translated character */
static short        cmap_byte[128];          /* the translation of a one byte character, plus one */

void
cmap_add(char *c1, char *c2)
{
  int i = dict_get(cmap, c1);
  if (i >= 0) {
    strcpy(cmap_dst[i], c2);
  } else if (cmap_n < NCMAPS) {
    strcpy(cmap_src[cmap_n], c1);
    strcpy(cmap_dst[cmap_n], c2);
    dict_put(cmap, cmap_src[cmap_n], cmap_n);
    if (c1[0] && !c1[1] && (unsigned char)c1[0] < 128)
      cmap_byte[(unsigned char)c1[0]] = cmap_n + 1;
    cmap_n++;
  } else {
    tr_full("translations of .tr", NCMAPS);
  }
}

char *
cmap_map(char *c)
{
  int i;

  /* every character of the text is asked about */
  if (c[0] && !c[1] && (unsigned char)c[0] < 128)
    i = cmap_byte[(unsigned char)c[0]] - 1;
  else
    i = dict_get(cmap, c);
  return i >= 0 ? cmap_dst[i] : c;
}

void
tr_tr(char **args)
{
  char *s = args[1];
  char  c1[GNLEN], c2[GNLEN];
  while (s && charread(&s, c1) >= 0) {
    if (charread(&s, c2) < 0)
      strcpy(c2, " ");
    cmap_add(c1, c2);
  }
}

/* character definition (.char) */
static char  cdef_src[NCDEFS][GNLEN]; /* source character */
static char *cdef_dst[NCDEFS];        /* character definition */
static int   cdef_fn[NCDEFS];         /* owning font */
static int   cdef_n;                  /* number of defined characters */
static int   cdef_expanding;          /* inside cdef_expand() call */

static int
cdef_find(char *c, int fn)
{
  int i;
  for (i = 0; i < cdef_n; i++)
    if ((!cdef_fn[i] || cdef_fn[i] == fn) && !strcmp(cdef_src[i], c))
      return i;
  return -1;
}

/* return the definition of the given character */
char *
cdef_map(char *c, int fn)
{
  int i = cdef_find(c, fn);
  return !cdef_expanding && i >= 0 ? cdef_dst[i] : NULL;
}

int
cdef_expand(struct wb *wb, char *s, int fn)
{
  char *d = cdef_map(s, fn);
  if (!d)
    return 1;
  cdef_expanding = 1;
  ren_parse(wb, d);
  cdef_expanding = 0;
  return 0;
}

#if FEATURE_TROFF_CHAR_DEFINE || FEATURE_TROFF_FONT_CHAR_DEFINE
static void
cdef_remove(char *fn, char *cs)
{
  char c[GNLEN];
  int  i;
  int  fp = fn ? dev_pos(fn) : -1;
  if (!cs || charread(&cs, c) < 0)
    return;
  for (i = 0; i < cdef_n; i++) {
    if (!strcmp(cdef_src[i], c)) {
      if (!fn || (fp > 0 && cdef_fn[i] == fp)) {
        free(cdef_dst[i]);
        cdef_dst[i]    = NULL;
        cdef_src[i][0] = '\0';
      }
    }
  }
}

static void
cdef_add(char *fn, char *cs, char *def)
{
  char c[GNLEN];
  int  i;
  if (!def || charread(&cs, c) < 0)
    return;
  i = cdef_find(c, fn ? dev_pos(fn) : -1);
  if (i < 0) {
    for (i = 0; i < cdef_n; i++)
      if (!cdef_dst[i])
        break;
    if (i == NCDEFS)
      tr_full("definitions of .char", NCDEFS);
    if (i == cdef_n)
      cdef_n++;
  }
  if (i >= 0 && i < cdef_n) {
    snprintf(cdef_src[i], sizeof(cdef_src[i]), "%s", c);
    cdef_dst[i] = emalloc(strlen(def) + 1);
    strcpy(cdef_dst[i], def);
    cdef_fn[i] = fn ? dev_pos(fn) : 0;
  }
}

#endif

#if FEATURE_TROFF_CHAR_DEFINE
void
tr_rchar(char **args)
{
  int i;
  for (i = 1; args[i]; i++)
    cdef_remove(NULL, args[i]);
}

void
tr_char(char **args)
{
  if (args[2])
    cdef_add(NULL, args[1], args[2]);
  else
    cdef_remove(NULL, args[1]);
}

#endif

#if FEATURE_TROFF_FONT_CHAR_DEFINE
void
tr_ochar(char **args)
{
  if (args[3])
    cdef_add(args[1], args[2], args[3]);
  else
    cdef_remove(args[1], args[2]);
}
#endif

void
chmap_init(void)
{
  cmap = dict_make(0);
}

void
chmap_done(void)
{
  int i;

  for (i = 0; i < cdef_n; i++)
    free(cdef_dst[i]);
  dict_free(cmap);
}
