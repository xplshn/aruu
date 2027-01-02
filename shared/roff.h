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
/* libroff: what the typesetter and the tools around it share */
#ifndef ROFF_H
#define ROFF_H

#include "utf.h"
#include "util.h"

#include <stdarg.h>

// a control character no document holds. the preprocessors put it in front of a name or an
// escape letter, and the typesetter reads that in the full language whatever the switches say
#define ROFF_MARK  "\002"
#define ROFF_MARKC '\002'
// an escape a preprocessor writes
#define ROFF_OWN "\\" ROFF_MARK
// the registers \w leaves the bounds of the ink in
#define ROFF_LLX ROFF_MARK "l"
#define ROFF_LLY ROFF_MARK "b"
#define ROFF_URX ROFF_MARK "r"
#define ROFF_URY ROFF_MARK "t"

// where fonts and macros are, and the variables which say otherwise
#define ROFF_FONTS      PREFIX "/share/roff/font"
#define ROFF_MACROS     PREFIX "/share/roff/tmac"
#define ROFF_FONTS_ENV  "ROFF_FONTS"
#define ROFF_MACROS_ENV "ROFF_MACROS"
#define ROFF_DEVICE_ENV "ROFF_DEVICE"
#define ROFF_DEVICE     "utf"

enum {
  PATHLEN = 1024, /* a file name */
  FNLEN   = 64,   /* a font name */
  GNLEN   = 32,   /* a glyph name */
  IDLEN   = 64,   /* the name a font file gives a glyph */
  WORDLEN = 256,  /* the glyphs of a word */
  NFEATS  = 128,  /* features of a font */
  NSCRPS  = 64,   /* scripts of a font */
  NLANGS  = 64    /* languages of a font */
};
/* the members of an array, counted as the ints which walk it */
#define NELEM(a) ((int)LEN(a))

#define GNFMT "%31s" /* a glyph name, as scanf reads it */

/* the device, as its DESC file says */
extern int dev_res;  /* units in an inch */
extern int dev_uwid; /* the size font widths are given at */
extern int dev_hor;  /* smallest horizontal movement */
extern int dev_vert; /* smallest vertical movement */
extern int
    dev_cell; /* of a terminal, where every character fills a cell or two: its width, else 0 */

#define SC_IN dev_res      /* units in an inch */
#define SC_PT (SC_IN / 72) /* units in a point */

// reads dir/devDEV/DESC: the globals above, and the names of the fonts it mounts into
// fonts[1..], *count being one past the last, unless fonts is NULL. -1 when there is no
// such file
int desc_read(const char *dir, const char *dev, char (*fonts)[FNLEN], int max, int *count);

/* fonts */
struct glyph {
  char         id[IDLEN];          /* device dependent identifier */
  char         name[GNLEN];        /* the first character mapped to it */
  struct font *font;               /* its font */
  short        wid;                /* width */
  short        llx, lly, urx, ury; /* bounding box */
  short        type;               /* ascender and descender */
  int          pos;                /* code */
  int          idx;                /* its number in its font */
};

// the direction of the text being laid out, which some features follow
extern int dir_do;

struct font *font_open(const char *path);
/* the font called name of the device dir/devDEV, or the file name when it has a slash */
struct font  *font_opendev(const char *dir, const char *dev, const char *name);
void          font_close(struct font *);
struct glyph *font_glyph(struct font *, char *id);
struct glyph *font_find(struct font *, char *name);
struct glyph *font_code(struct font *, int code); /* by the number its font file gives it */
int           font_map(struct font *, char *name, char *id);
int           font_mapped(struct font *, char *name);
int           font_special(struct font *);
int           font_wid(struct font *, int sz, int w);
int           font_gwid(struct font *, struct font *cfn, int sz, int w);
int           font_swid(struct font *, int sz, int ss);
void          font_setcs(struct font *, int cs, int ps);
int           font_getcs(struct font *);
void          font_setbd(struct font *, int bd);
int           font_getbd(struct font *);
void          font_track(struct font *, int s1, int n1, int s2, int n2);
void          font_setzoom(struct font *, int zoom);
int           font_zoom(struct font *, int sz);
int           font_feat(struct font *, char *name, int val);
void          font_scrp(struct font *, char *name);
void          font_lang(struct font *, char *name);
int           font_layout(
              struct font *,
              struct glyph **src,
              int            nsrc,
              int            sz,
              struct glyph **dst,
              int           *dmap,
              int           *x,
              int           *y,
              int           *xadv,
              int           *yadv,
              int            lg,
              int            kn
          );
char         *font_name(struct font *);
char         *font_path(struct font *); /* the font file to embed, or "" */
char         *font_desc(struct font *); /* the description it was read from */
int           font_glnum(struct font *, struct glyph *);
struct glyph *font_glget(struct font *, int id);

/* sets of integers by integer */
struct iset *iset_make(void);
void         iset_free(struct iset *);
int         *iset_get(struct iset *, int key);
void         iset_put(struct iset *, int key, int ent);
int          iset_len(struct iset *, int key);
int          iset_has(struct iset *, int key, int ent);

/* integers by string. dupkeys: the keys are copied, else they stay the callers */
struct dict *dict_make(int tabsz, int dupkeys);
void         dict_free(struct dict *);
void         dict_put(struct dict *, char *key, int val);
int          dict_get(struct dict *, char *key);
int          dict_idx(struct dict *, char *key);
char        *dict_key(struct dict *, int idx);

/* integers by the prefix of a string */
struct pref *pref_make(void);
void         pref_free(struct pref *);
void         pref_put(struct pref *, char *key, int val);
int          pref_prefix(struct pref *, char *key, int *idx);

/* strings which grow */
struct sbuf {
  char *s;  /* the buffer */
  int   sz; /* its size */
  int   n;  /* the length of the string in it */
};

void         sbuf_init(struct sbuf *);
void         sbuf_done(struct sbuf *);
struct sbuf *sbuf_make(void);          /* on the heap */
void         sbuf_free(struct sbuf *); /* of one from sbuf_make */
char        *sbuf_take(struct sbuf *); /* the string of one from sbuf_make, freeing it */
char        *sbuf_out(struct sbuf *);  /* its string, leaving it empty */
char        *sbuf_buf(struct sbuf *);
void         sbuf_add(struct sbuf *, int c);
void         sbuf_mem(struct sbuf *, const char *s, int len);
void         sbuf_append(struct sbuf *, const char *s);
void         sbuf_printf(struct sbuf *, const char *fmt, ...);
void         sbuf_vprintf(struct sbuf *, const char *fmt, va_list ap);
void         sbuf_cut(struct sbuf *, int n);
int          sbuf_len(struct sbuf *);
int          sbuf_empty(struct sbuf *);

/* one character of utf-8, its bytes kept as they are */
int utf8read(char **s, char *d);          /* from a string, moving it. the bytes read */
int utf8next(char *s, int (*next)(void)); /* from a stream. 0 at its end */
int utf8one(const char *s);               /* whether s is one character */

/* colours */
#define CLR_R(c)         (((c) >> 16) & 0xff)
#define CLR_G(c)         (((c) >> 8) & 0xff)
#define CLR_B(c)         ((c) & 0xff)
#define CLR_RGB(r, g, b) (((r) << 16) | ((g) << 8) | (b))

char *clr_str(int c); /* in a static buffer */
int   clr_get(const char *s);
int   clr_known(const char *s); /* whether it names a colour */

#endif
