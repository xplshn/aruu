/* a page as the text of a terminal: a grid of cells, printed when the page ends */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "post.h"

enum { BOLD = 1, UNDER = 2 };

struct cell {
  char s[GNLEN]; /* the character, "" where there is none */
  char style;    /* BOLD and UNDER */
  char covered;  /* the second half of a wide character */
};

static struct row {
  struct cell *c;
  int          n, sz;
}         *rows;
static int nrows, rowsz;
static int curh, curv, curfn;
static int overstrike = 1;

static struct cell *
cell_at(int y, int x)
{
  struct row *r;

  if (y >= rowsz) {
    int sz = y + 64;

    rows  = erecallocarray(rows, rowsz, sz, sizeof(rows[0]));
    rowsz = sz;
  }
  if (y >= nrows)
    nrows = y + 1;
  r = &rows[y];
  if (x >= r->sz) {
    int sz = x + 96;

    r->c  = erecallocarray(r->c, r->sz, sz, sizeof(r->c[0]));
    r->sz = sz;
  }
  if (x >= r->n)
    r->n = x + 1;
  return &r->c[x];
}

/* a font of a terminal is one file under several names: B, I or BI, after a C for constant width or
 * not */
static int
style_of(struct font *fn)
{
  const char *path = fn ? font_desc(fn) : "";
  const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;

  return (strchr(name, 'B') ? BOLD : 0) | (strchr(name, 'I') ? UNDER : 0);
}

static void
txt_outc(char *c)
{
  struct glyph *g = dev_glyph(c, curfn);
  const char   *s = g ? g->id : c;
  struct cell  *cell;
  int           x, y, style;

  if (!dev_cell)
    eprintf("text is written from the input of a terminal device\n");
  x     = curh > 0 ? curh / dev_cell : 0;
  y     = curv > dev_vert ? curv / dev_vert - 1 : 0;
  style = style_of(dev_font(curfn));
  cell  = cell_at(y, x);
  /* what is printed over a character makes it bold or underlined, as on paper */
  if (cell->s[0] && !strcmp(cell->s, s))
    style |= cell->style | BOLD;
  else if (cell->s[0] && !strcmp(cell->s, "_"))
    style |= UNDER;
  else if (cell->s[0] && !strcmp(s, "_")) {
    cell->style |= UNDER;
    return;
  }
  snprintf(cell->s, sizeof(cell->s), "%s", s);
  cell->style   = style;
  cell->covered = 0;
  if (g && g->wid > dev_cell)
    cell_at(y, x + 1)->covered = 1;
}

static void
txt_flush(void)
{
  int x, y, last;

  for (last = nrows; last > 0 && !rows[last - 1].n; last--)
    ;
  for (y = 0; y < last; y++) {
    for (x = 0; x < rows[y].n; x++) {
      const struct cell *c = &rows[y].c[x];

      if (c->covered)
        continue;
      if (!c->s[0]) {
        putchar(' ');
        continue;
      }
      if (overstrike && c->style & UNDER)
        fputs("_\b", stdout);
      if (overstrike && c->style & BOLD)
        printf("%s\b", c->s);
      fputs(c->s, stdout);
    }
    putchar('\n');
  }
  for (y = 0; y < nrows; y++) {
    if (rows[y].n)
      memset(rows[y].c, 0, rows[y].n * sizeof(rows[y].c[0]));
    rows[y].n = 0;
  }
  nrows = 0;
}

static void
txt_outh(int h)
{
  curh = h;
}

static void
txt_outv(int v)
{
  curv = v;
}

static void
txt_outrel(int h, int v)
{
  curh += h;
  curv += v;
}

static void
txt_outfont(int f)
{
  curfn = f;
}

static void
txt_outset(char *var, char *val)
{
  if (!strcmp(var, "style") && (!strcmp(val, "none") || !strcmp(val, "overstrike")))
    overstrike = !strcmp(val, "overstrike");
  else
    post_failed("text knows no %s of %s\n", var, val);
}

static void
txt_docpageend(int n)
{
  (void)n;
  txt_flush();
}

static void
txt_doctrailer(int pages)
{
  int y;

  (void)pages;
  for (y = 0; y < rowsz; y++)
    free(rows[y].c);
  free(rows);
  rows  = NULL;
  nrows = rowsz = 0;
}

/* a terminal has no sizes, colours, pictures, lines or links */
static void
no_int(int a)
{
  (void)a;
}

static void
no_ints2(int a, int b)
{
  (void)a;
  (void)b;
}

static void
no_ints4(int a, int b, int c, int d)
{
  (void)a;
  (void)b;
  (void)c;
  (void)d;
}

static void
no_str(char *s)
{
  (void)s;
}

static void
no_str2(char *a, char *b)
{
  (void)a;
  (void)b;
}

static void
no_embed(char *path, int w, int h)
{
  (void)path;
  (void)w;
  (void)h;
}

static void
no_out(char *s, ...)
{
  (void)s;
}

static void
no_mark(int n, char (*desc)[256], int *page, int *off, int *level)
{
  (void)n;
  (void)desc;
  (void)page;
  (void)off;
  (void)level;
}

static void
no_name(int n, char (*desc)[64], int *page, int *off)
{
  (void)n;
  (void)desc;
  (void)page;
  (void)off;
}

static void
no_void(void)
{
}

static void
no_header(char *title, int w, int h, int linewidth)
{
  (void)title;
  (void)w;
  (void)h;
  (void)linewidth;
}

const struct backend txt_backend = {
    .name       = "txt",
    .out        = no_out,
    .outc       = txt_outc,
    .outh       = txt_outh,
    .outv       = txt_outv,
    .outrel     = txt_outrel,
    .outfont    = txt_outfont,
    .outsize    = no_int,
    .outcolor   = no_int,
    .outrotate  = no_int,
    .outeps     = no_embed,
    .outpdf     = no_embed,
    .outlink    = no_embed,
    .outmark    = no_mark,
    .outname    = no_name,
    .outinfo    = no_str2,
    .outset     = txt_outset,
    .outpage    = no_void,
    .outmnt     = no_int,
    .outgname   = no_int,
    .drawbeg    = no_void,
    .drawend    = no_ints2,
    .drawmbeg   = no_str,
    .drawmend   = no_str,
    .drawl      = no_ints2,
    .drawc      = no_int,
    .drawe      = no_ints2,
    .drawa      = no_ints4,
    .draws      = no_ints4,
    .docheader  = no_header,
    .doctrailer = txt_doctrailer,
    .docpagebeg = no_int,
    .docpageend = txt_docpageend,
};
