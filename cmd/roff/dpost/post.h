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
#include "roff.h"

enum { NFONTS = 1024 }; /* mounted fonts */

/* output device functions */
int           dev_open(const char *dir, const char *dev);
void          dev_close(void);
int           dev_mnt(int pos, char *id, char *name);
struct font  *dev_font(int fn);
int           dev_fontid(struct font *fn);
struct glyph *dev_glyph(char *c, int fn);
struct font  *dev_fontopen(char *name);

/* s as a PDF text string, in a static buffer */
char *pdftext_static(char *s);

/* the whole of a file a page embeds. -1 when it cannot be read, which is said */
int post_readfile(struct sbuf *, const char *path);
/* a page which is not what was asked for: said, and the exit status says so too */
void post_failed(const char *fmt, ...);
/* the value of a variable which is a number from 0 on. -1 when it is none, which is said */
int post_number(const char *var, const char *val);

// what a document says about itself, by -t and \X'info'. a format without pages has no use for it
enum { INFO_TITLE, INFO_AUTHOR, INFO_SUBJECT, INFO_KEYWORDS, INFO_CREATOR, NINFO };
extern const char *const post_infokeys[NINFO];
extern char              post_info[NINFO][256];

/* what writes a page: a backend for each format */
struct backend {
  const char *name;
  void (*out)(char *s, ...);
  void (*outc)(char *s);
  void (*outh)(int h);
  void (*outv)(int v);
  void (*outrel)(int h, int v);
  void (*outfont)(int f);
  void (*outsize)(int s);
  void (*outheight)(int h);  /* the height of characters in points, their size when 0 */
  void (*outslant)(int deg); /* leaning to the right */
  void (*outcolor)(int c);
  void (*outrotate)(int deg);
  void (*outeps)(char *eps, int hwid, int vwid);
  void (*outpdf)(char *pdf, int hwid, int vwid);
  void (*outlink)(char *dst, int hwid, int vwid);
  void (*outmark)(int n, char (*desc)[256], int *page, int *off, int *level);
  void (*outname)(int n, char (*desc)[64], int *page, int *off);
  void (*outset)(char *var, char *val);
  void (*outpage)(void);
  void (*outmnt)(int f);
  void (*outgname)(int g);
  void (*drawt)(int n); /* the thickness of lines, the default one when below 0 */
  void (*drawbeg)(void);
  void (*drawend)(int close, int fill);
  void (*drawmbeg)(char *s);
  void (*drawmend)(char *s);
  void (*drawl)(int h, int v);
  void (*drawc)(int c);
  void (*drawe)(int h, int v);
  void (*drawa)(int h1, int v1, int h2, int v2);
  void (*draws)(int h1, int v1, int h2, int v2);
  void (*docheader)(char *title, int pagewidth, int pageheight, int linewidth);
  void (*doctrailer)(int pages);
  void (*docpagebeg)(int n);
  void (*docpageend)(int n);
};

extern const struct backend ps_backend;
extern const struct backend pdf_backend;
extern const struct backend txt_backend;

/* reading PDF files */
int pdf_ws(char *pdf, int len, int pos);
int pdf_len(char *pdf, int len, int pos);
int pdf_type(char *pdf, int len, int pos);
int pdf_dval(char *pdf, int len, int pos, char *key);
int pdf_dkey(char *pdf, int len, int pos, int key);
int pdf_lval(char *pdf, int len, int pos, int idx);
int pdf_trailer(char *pdf, int len);
int pdf_obj(char *pdf, int len, int pos, int *obj, int *rev);
int pdf_find(char *pdf, int len, int obj, int rev);
int pdf_ref(char *pdf, int len, int pos);
int pdf_dval_val(char *pdf, int len, int pos, char *key);
int pdf_dval_obj(char *pdf, int len, int pos, char *key);
