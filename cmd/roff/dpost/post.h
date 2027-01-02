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
/* what the reader of dpost and the writers of its formats share */
#include <stddef.h>

#include "roff.h"

#define PI 3.14159265358979323846

/* where the next character goes and how it is set. the reader moves it, a format reads it */
struct cursor {
  int          h, v;   /* in the units of the device */
  struct font *font;   /* NULL until one is chosen */
  int          size;   /* in points */
  int          height; /* of the characters in points, their size when 0 */
  int          slant;  /* in degrees to the right */
  int          colour;
};

extern struct cursor at;

/* what is asked of the whole document */
struct job {
  int    width, height; /* of the paper, in tenths of a millimetre */
  int    linewidth;     /* of lines, in thousandths of an em */
  int    copies;
  int    up; /* pages on each sheet of paper */
  double magnify;
  int    glyph_names; /* PostScript draws every glyph by its name */
};

extern struct job job;

/* a named place or a bookmark */
struct dest {
  char *text;
  int   page; /* of the output, counted from 1. 0 when it is on none */
  int   off;  /* down the page, in units of the device */
  int   level;
};

// what a document says about itself
enum { INFO_TITLE, INFO_AUTHOR, INFO_SUBJECT, INFO_KEYWORDS, INFO_CREATOR, NINFO };
extern const char *const info_keys[NINFO];
extern const char       *info[NINFO];

// what writes a format. what is NULL is beyond it. a shape starts at the cursor with path,
// and each piece goes from the cursor, which the reader moves past it afterwards
struct backend {
  const char *name;        /* as -f takes it */
  const char *noun;        /* as a message says it */
  int         shows_names; /* a glyph no font has is written by its name */
  void (*begin)(void);
  void (*end)(void);
  void (*page)(int number, int ordinal); /* what troff calls it, and which of the output it is */
  void (*pageend)(void);
  /* a sheet of paper, around the one or more pages on it. NULL when it has one page */
  void (*sheet)(int number, int ordinal);
  void (*sheetend)(void);
  void (*glyph)(struct glyph *g, const char *name);
  void (*path)(void);
  void (*line)(int h, int v);
  void (*ellipse)(int width, int height);
  void (*arc)(int h1, int v1, int h2, int v2);
  void (*spline)(int h1, int v1, int h2, int v2);
  void (*stroke)(int close, int fill);
  void (*thickness)(int units); /* of lines, the usual one when below 0 */
  void (*turn)(int degrees);
  void (*code)(const char *request, const char *text); /* PostScript, as it is */
  const char *pictures; /* the request which puts a file into the page: eps or pdf */
  void (*picture)(const char *path, int width, int height);
  void (*link)(const char *target, int width, int height);
  void (*names)(const struct dest *d, size_t n);
  void (*marks)(const struct dest *d, size_t n);
  int (*set)(const char *name, const char *value); /* -1 when it has no such variable */
};

extern const struct backend ps_backend;
extern const struct backend txt_backend;
#if FEATURE_DPOST_PDF
extern const struct backend pdf_backend;
#endif

/* the paper in points */
void post_paper(int *width, int *height);
/* the sheet a page of the output is on, both counted from 1 */
int post_sheet(int page);
/* the matrix from the points of a page to those of its sheet, as PDF and PostScript take it */
void post_lay(int page, double m[6]);
/* a point of a page moved to where it is on the sheet */
void post_onsheet(int page, double *x, double *y);
/* where the place so far down a page, in units of the device, is on its sheet. the sheet */
int post_place(int page, int down, double *x, double *y);

/* the fonts of the device the input was formatted for */
void         dev_open(const char *dir, const char *device);
void         dev_close(void);
struct font *dev_mount(int position, const char *name);
struct font *dev_font(int position);
struct font *dev_fontopen(const char *name); /* one more of the caller, to close itself */

/* the whole of a file, or of the standard input for -. -1 when it cannot be read, which is said */
int post_readfile(struct sbuf *, const char *path);
/* a page which is not what was asked for: said, and the exit status says so too */
void post_failed(const char *fmt, ...);
/* the value of a variable which is a number from 0 on. -1 when it is none, which is said */
int post_number(const char *name, const char *value);

/* s as a string of PDF, which pdfmark of PostScript takes as well */
void post_string(struct sbuf *, const char *s);
/* s as a name of PDF or PostScript, without the slash */
void post_name(struct sbuf *, const char *s);

#if FEATURE_DPOST_PDF && FEATURE_DPOST_PICTURES
/* the first page of another PDF, as the parts of a form object */
struct form {
  double      box[4]; /* what of its page is shown */
  int         turn;   /* clockwise, as the page says */
  struct sbuf dict;   /* /Resources and the filter of the content */
  struct sbuf content;
};

// objects the page refers to are written through these as they are met
struct sink {
  int (*number)(void);                                /* a number of a new object */
  void (*object)(int number, const char *, size_t n); /* its body */
};

/* NULL and the form is filled, or why not */
const char *form_read(struct form *, const unsigned char *pdf, size_t len, const struct sink *);
#endif
