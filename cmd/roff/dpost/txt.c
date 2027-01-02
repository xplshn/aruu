/* a page as the text of a terminal: a grid of cells, printed when the page ends. what is drawn with
 * lines goes into the same grid as the characters which draw boxes, and text is kept over it */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "post.h"

enum { BOLD = 1, UNDER = 2 };

/* the ways lines leave a cell, and whether their corner is round */
enum { LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8, ROUND = 16 };

struct cell {
  char          s[GNLEN]; /* the character, "" where there is none */
  char          style;    /* BOLD and UNDER */
  char          covered;  /* the second half of a wide character */
  unsigned char ink;      /* the lines through it */
  const char   *mark;     /* what is drawn there and is no line */
  int           colour;
};

/* a position on the page, in the units of the device */
struct spot {
  int h, v;
};

struct spots {
  struct spot *p;
  int          n, sz;
};

/* an arrow head, placed when the page is whole and it is known what it points at */
struct arrow {
  int y, x, dx, dy, colour;
};

static struct row {
  struct cell *c;
  int          n, sz;
}         *rows;
static int nrows, rowsz;
static enum { PLAIN, OVERSTRIKE, SGR } how = OVERSTRIKE;

/* the shape being drawn: the ends of its straight parts, points along its curves, its ellipse */
static struct spots corners, dots;
static struct spot  pen, round_at, round_size;
static int          has_round;

static struct arrow *arrows;
static int           narrows, arrowsz;

/* no terminal is this large, and a grid of that size would take all memory */
enum { WIDEST = 1 << 13, LONGEST = 1 << 16 };

static struct cell *
cell_at(int y, int x)
{
  struct row *r;

  if (x >= WIDEST || y >= LONGEST) {
    static struct cell lost;
    static int         said;

    if (!said++)
      post_failed("what is drawn is far off the page\n");
    return &lost;
  }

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
txt_glyph(struct glyph *g, const char *name)
{
  const char  *s = g ? g->id : name;
  struct cell *cell;
  int          x, y, style;

  x     = at.h > 0 ? at.h / dev_cell : 0;
  y     = at.v > dev_vert ? at.v / dev_vert - 1 : 0;
  style = style_of(g ? g->font : at.font);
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
  cell->colour  = at.colour;
  cell->covered = 0;
  if (g && g->wid > dev_cell)
    cell_at(y, x + 1)->covered = 1;
}

static int
column(int h)
{
  return h > 0 ? h / dev_cell : 0;
}

/* the row of a horizontal line: a line half way down a row belongs to the one it begins */
static int
row(int v)
{
  int y = (v + dev_vert / 2) / dev_vert - 1;

  return y > 0 ? y : 0;
}

static void
add_spot(struct spots *s, int h, int v)
{
  if (s->n == s->sz) {
    s->sz = s->sz ? 2 * s->sz : 16;
    s->p  = ereallocarray(s->p, s->sz, sizeof(s->p[0]));
  }
  s->p[s->n].h = h;
  s->p[s->n].v = v;
  s->n++;
}

/* a cell which is drawn in, in the colour of the moment */
static struct cell *
drawn_at(int y, int x)
{
  struct cell *c = cell_at(y, x);

  c->colour = at.colour;
  return c;
}

/* a straight line. one shorter than a cell is a piece of a broken line */
static void
line(struct spot a, struct spot b)
{
  int x0 = column(a.h), y0 = row(a.v), x1 = column(b.h), y1 = row(b.v);
  int x, y;

  if (a.v == b.v && abs(b.h - a.h) < dev_cell) {
    if (a.h != b.h)
      drawn_at(y0, x0)->mark = "\u254c";
    return;
  }
  if (a.h == b.h && abs(b.v - a.v) < dev_vert) {
    if (a.v != b.v)
      drawn_at(y0, x0)->mark = "\u254e";
    return;
  }
  if (y0 == y1) {
    for (x = MIN(x0, x1); x <= MAX(x0, x1); x++)
      drawn_at(y0, x)->ink |= (x > MIN(x0, x1) ? LEFT : 0) | (x < MAX(x0, x1) ? RIGHT : 0);
  } else if (x0 == x1) {
    for (y = MIN(y0, y1); y <= MAX(y0, y1); y++)
      drawn_at(y, x0)->ink |= (y > MIN(y0, y1) ? UP : 0) | (y < MAX(y0, y1) ? DOWN : 0);
  } else { /* slanted */
    int steps = MAX(abs(x1 - x0), abs(y1 - y0)), i;

    for (i = 0; i <= steps; i++) {
      x                    = x0 + (int)lround((double)(x1 - x0) * i / steps);
      y                    = y0 + (int)lround((double)(y1 - y0) * i / steps);
      drawn_at(y, x)->mark = (x1 > x0) == (y1 > y0) ? "\\" : "/";
    }
  }
}

/* an ellipse is a box with round corners, or a dot when there is no room for one */
static void
oval(struct spot left, int w, int h)
{
  struct spot a = {left.h, left.v - h / 2}, b = {left.h + w, left.v - h / 2};
  struct spot c = {left.h + w, left.v + h / 2}, d = {left.h, left.v + h / 2};

  if (column(b.h) - column(a.h) < 2 || row(d.v) - row(a.v) < 2) {
    drawn_at(row(left.v), column(left.h + w / 2))->mark = "o";
    return;
  }
  line(a, b);
  line(b, c);
  line(d, c);
  line(a, d);
  drawn_at(row(a.v), column(a.h))->ink |= ROUND;
  drawn_at(row(b.v), column(b.h))->ink |= ROUND;
  drawn_at(row(c.v), column(c.h))->ink |= ROUND;
  drawn_at(row(d.v), column(d.h))->ink |= ROUND;
}

/* the head of an arrow is the filled triangle which begins at its tip */
static void
arrow_head(const struct spot *p)
{
  double        dx = (p[0].h - (p[1].h + p[2].h) / 2.0) / dev_cell;
  double        dy = (p[0].v - (p[1].v + p[2].v) / 2.0) / dev_vert;
  struct arrow *a;

  if (narrows == arrowsz) {
    arrowsz = arrowsz ? 2 * arrowsz : 16;
    arrows  = ereallocarray(arrows, arrowsz, sizeof(arrows[0]));
  }
  a         = &arrows[narrows++];
  a->x      = column(p[0].h);
  a->y      = row(p[0].v);
  a->dx     = fabs(dx) >= fabs(dy) ? (dx > 0 ? 1 : -1) : 0;
  a->dy     = a->dx ? 0 : (dy > 0 ? 1 : -1);
  a->colour = at.colour;
}

/* a head which would hide a line across its tip stands before it */
static void
place_arrows(void)
{
  int i;

  for (i = 0; i < narrows; i++) {
    const struct arrow *a = &arrows[i];
    struct cell        *c = cell_at(a->y, a->x);
    int                 x = a->x, y = a->y;

    if (c->ink & (a->dx ? UP | DOWN : LEFT | RIGHT)) {
      c->ink &= ~(a->dx > 0 ? LEFT : a->dx < 0 ? RIGHT : a->dy > 0 ? UP : DOWN);
      x = MAX(x - a->dx, 0);
      y = MAX(y - a->dy, 0);
    }
    c         = cell_at(y, x);
    c->mark   = a->dx > 0 ? ">" : a->dx < 0 ? "<" : a->dy > 0 ? "v" : "^";
    c->colour = a->colour;
  }
  narrows = 0;
}

static const char *
joint(int ink)
{
  /* by the bits LEFT, RIGHT, UP and DOWN */
  static const char *const square[16] = {
      "",
      "\u2500",
      "\u2500",
      "\u2500",
      "\u2502",
      "\u2518",
      "\u2514",
      "\u2534",
      "\u2502",
      "\u2510",
      "\u250c",
      "\u252c",
      "\u2502",
      "\u2524",
      "\u251c",
      "\u253c",
  };

  if (ink & ROUND) {
    switch (ink & ~ROUND) {
      case LEFT | UP:
        return "\u256f";
      case RIGHT | UP:
        return "\u2570";
      case LEFT | DOWN:
        return "\u256e";
      case RIGHT | DOWN:
        return "\u256d";
    }
  }
  return square[ink & 15];
}

/* tells a terminal what the next characters are written with, when that changes */
static void
sgr(int style, int clr)
{
  static int was_style, was_colour;

  if (style == was_style && clr == was_colour)
    return;
  fputs("\033[0", stdout);
  if (style & BOLD)
    fputs(";1", stdout);
  if (style & UNDER)
    fputs(";4", stdout);
  if (clr)
    printf(";38;2;%d;%d;%d", CLR_R(clr), CLR_G(clr), CLR_B(clr));
  putchar('m');
  was_style  = style;
  was_colour = clr;
}

static void
print_page(int last)
{
  int x, y;

  for (y = 0; y < last; y++) {
    for (x = 0; x < rows[y].n; x++) {
      const struct cell *c = &rows[y].c[x];

      if (c->covered)
        continue;
      if (!c->s[0]) {
        const char *s = c->mark ? c->mark : joint(c->ink);

        if (how == SGR)
          sgr(0, *s ? c->colour : 0);
        fputs(*s ? s : " ", stdout);
        continue;
      }
      if (how == SGR)
        sgr(c->style, c->colour);
      if (how == OVERSTRIKE && c->style & UNDER)
        fputs("_\b", stdout);
      if (how == OVERSTRIKE && c->style & BOLD)
        printf("%s\b", c->s);
      fputs(c->s, stdout);
    }
    sgr(0, 0);
    putchar('\n');
  }
}

static void
txt_flush(void)
{
  int i, y, last;

  place_arrows();
  for (last = nrows; last > 0 && !rows[last - 1].n; last--)
    ;
  for (i = 0; i < job.copies; i++)
    print_page(last);
  for (y = 0; y < nrows; y++) {
    if (rows[y].n)
      memset(rows[y].c, 0, rows[y].n * sizeof(rows[y].c[0]));
    rows[y].n = 0;
  }
  nrows = 0;
}

static void
txt_path(void)
{
  corners.n = dots.n = 0;
  has_round          = 0;
  pen.h              = at.h;
  pen.v              = at.v;
  add_spot(&corners, at.h, at.v);
}

static void
txt_line(int h, int v)
{
  pen.h = at.h + h;
  pen.v = at.v + v;
  add_spot(&corners, pen.h, pen.v);
}

static void
txt_ellipse(int w, int h)
{
  round_at.h   = at.h;
  round_at.v   = at.v;
  round_size.h = w;
  round_size.v = h;
  has_round    = 1;
}

/* an arc about the centre (h1, v1) from here, anticlockwise to (h2, v2) from the centre */
static void
txt_arc(int h1, int v1, int h2, int v2)
{
  int    ch = at.h + h1, cv = at.v + v1;
  double r     = hypot(h1, v1);
  double a     = atan2(v1, -h1);
  double sweep = atan2(-v2, h2) - a;
  int    n, i;

  while (sweep <= 0)
    sweep += 2 * PI;
  /* a quarter turn which fits in a cell is the round corner of a box, where its two ends would
   * meet */
  if (r <= 1.5 * dev_vert && fabs(sweep - PI / 2) < 0.05) {
    int hx = at.h + h1 + h2, vx = at.v + v1 + v2; /* where it ends */
    int x = at.h + hx - ch, y = at.v + vx - cv;   /* the corner */
    int sides = ((at.h + hx > 2 * x) ? RIGHT : LEFT) | ((at.v + vx > 2 * y) ? DOWN : UP);

    drawn_at(row(y), column(x))->ink |= sides | ROUND;
    return;
  }
  n = (int)(r * sweep / dev_cell) + 1;
  for (i = 0; i <= n; i++)
    add_spot(&dots, ch + (int)(r * cos(a + sweep * i / n)), cv - (int)(r * sin(a + sweep * i / n)));
}

/* a piece of a spline: from the pen, bent towards the next point, to half way past it */
static void
txt_spline(int h1, int v1, int h2, int v2)
{
  struct spot bend = {at.h + h1, at.v + v1};
  struct spot to   = {bend.h + h2 / 2, bend.v + v2 / 2};
  int n = (abs(bend.h - pen.h) + abs(to.h - bend.h) + abs(bend.v - pen.v) + abs(to.v - bend.v))
              / dev_cell
          + 1;
  int i;

  for (i = 0; i <= n; i++) {
    double t = (double)i / n, u = 1 - t;

    add_spot(
        &dots,
        (int)(u * u * pen.h + 2 * u * t * bend.h + t * t * to.h),
        (int)(u * u * pen.v + 2 * u * t * bend.v + t * t * to.v)
    );
  }
  pen = to;
}

/* a terminal shows the outline of what is drawn, and of what is filled only the heads of arrows */
static void
txt_stroke(int close, int fill)
{
  int i;

  if (fill) {
    if (corners.n == 3)
      arrow_head(corners.p);
    return;
  }
  for (i = 1; i < corners.n; i++)
    line(corners.p[i - 1], corners.p[i]);
  if (close && corners.n > 2)
    line(corners.p[corners.n - 1], corners.p[0]);
  if (has_round)
    oval(round_at, round_size.h, round_size.v);
  for (i = 0; i < dots.n; i++)
    drawn_at(row(dots.p[i].v), column(dots.p[i].h))->mark = "\u00b7";
}

static void
txt_turn(int degrees)
{
  static int said;

  if (degrees && !said++)
    weprintf("a terminal cannot turn text\n");
}

static int
txt_set(const char *name, const char *value)
{
  static const char *const styles[] = {
      [PLAIN] = "none", [OVERSTRIKE] = "overstrike", [SGR] = "sgr"
  };
  size_t i;

  for (i = 0; !strcmp(name, "style") && i < LEN(styles); i++) {
    if (!strcmp(value, styles[i])) {
      how = i;
      return 0;
    }
  }
  return -1;
}

static void
txt_begin(void)
{
  if (!dev_cell)
    eprintf("text is written from the input of a terminal device\n");
  if (job.magnify != 1)
    post_failed("text cannot be magnified\n");
}

static void
txt_end(void)
{
  int y;

  for (y = 0; y < rowsz; y++)
    free(rows[y].c);
  free(rows);
  free(corners.p);
  free(dots.p);
  free(arrows);
  rows  = NULL;
  nrows = rowsz = 0;
}

/* a terminal has no sizes, weights of lines or links, whose addresses the macros write out */
const struct backend txt_backend = {
    .name        = "txt",
    .noun        = "text",
    .shows_names = 1,
    .begin       = txt_begin,
    .end         = txt_end,
    .pageend     = txt_flush,
    .glyph       = txt_glyph,
    .path        = txt_path,
    .line        = txt_line,
    .ellipse     = txt_ellipse,
    .arc         = txt_arc,
    .spline      = txt_spline,
    .stroke      = txt_stroke,
    .turn        = txt_turn,
    .set         = txt_set,
};
