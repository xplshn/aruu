/* see LICENSE file for copyright and license details */
/*
 * the requests which draw a picture. every piece is a line of its own which starts at the top left
 * corner and is taken back by .sp, and the height of the picture is spaced over at the end. from
 * here on y grows downwards, as it does on a page
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pic.h"

#define DELIM "\a" /* of \w, which no text holds */

/* the straight pieces a curve is broken into to be dashed */
enum { STEPS = 128 };

static struct point origin; /* the top left corner of the picture */
static double       unit;   /* inches in one unit of the picture */
static const char  *ink;    /* the colour of the piece being drawn, or NULL */

static double
px(double x)
{
  return (x - origin.x) * unit;
}

static double
py(double y)
{
  return (origin.y - y) * unit;
}

/* begins a piece at the point p; its baseline is a line below the top of the picture */
static void
at(struct point p)
{
  printf("\\h'%.3fi'\\v'%.3fi-1v'", px(p.x), py(p.y));
  if (ink)
    printf(ROFF_OWN "m[" ROFF_MARK "%s]", ink);
}

static void
done(void)
{
  if (ink)
    fputs(ROFF_OWN "m[" ROFF_MARK "]", stdout);
  fputs("\n.sp -1\n", stdout);
}

/* the motion from a to b */
static void
delta(struct point a, struct point b)
{
  printf(" %.3fi %.3fi", (b.x - a.x) * unit, (a.y - b.y) * unit);
}

static void
segment(struct point a, struct point b)
{
  at(a);
  fputs("\\D'l", stdout);
  delta(a, b);
  putchar('\'');
  done();
}

/* a run of straight pieces, whole, in dashes or in dots */
static void
stroke(const struct object *o, const struct point *p, int n)
{
  double on, period, gone = 0;
  int    i;

  if ((!o->dashed && !o->dotted) || o->dash <= 0) {
    for (i = 1; i < n; i++)
      segment(p[i - 1], p[i]);
    return;
  }
  on     = o->dotted ? o->dash / 20 : o->dash;
  period = o->dotted ? o->dash : 2 * o->dash;
  /* the pattern goes on from one piece to the next */
  for (i = 1; i < n; i++) {
    struct point a = p[i - 1], b = p[i];
    double       len = hypot(b.x - a.x, b.y - a.y), d;

    for (d = -fmod(gone, period); len > 0 && d < len; d += period) {
      double       from = fmax(d, 0), to = fmin(d + on, len);
      struct point q = {a.x + (b.x - a.x) * from / len, a.y + (b.y - a.y) * from / len};
      struct point r = {a.x + (b.x - a.x) * to / len, a.y + (b.y - a.y) * to / len};

      if (to > from)
        segment(q, r);
    }
    gone += len;
  }
}

static struct point
oncircle(struct point c, double rx, double ry, double angle)
{
  struct point p = {c.x + rx * cos(angle), c.y + ry * sin(angle)};

  return p;
}

/* a piece of an ellipse about c from angle over sweep, anticlockwise when sweep is above 0 */
static void
curve(const struct object *o, struct point c, double rx, double ry, double angle, double sweep)
{
  struct point p[STEPS + 1], from, to;
  int          i;

  if (o->dashed || o->dotted) {
    for (i = 0; i <= STEPS; i++)
      p[i] = oncircle(c, rx, ry, angle + sweep * i / STEPS);
    stroke(o, p, STEPS + 1);
    return;
  }
  if (sweep < 0) { /* troff draws arcs anticlockwise */
    angle += sweep;
    sweep = -sweep;
  }
  from = oncircle(c, rx, rx, angle);
  to   = oncircle(c, rx, rx, angle + sweep);
  at(from);
  fputs("\\D'a", stdout);
  delta(from, c);
  delta(c, to);
  putchar('\'');
  done();
}

/* the corners of a polygon, closed, filled when fill */
static void
polygon(const struct point *p, int n, int fill)
{
  int i;

  at(p[0]);
  printf("\\D'%c", fill ? 'P' : 'p');
  for (i = 1; i < n; i++)
    delta(p[i - 1], p[i]);
  putchar('\'');
  done();
}

/* the colour of the inside of what is filled: a named one, or a grey from 0 white to 1 black */
static const char *
inside(const struct object *o)
{
  static char grey[8];
  int         g;

  if (o->shade)
    return o->shade;
  if (o->fill < 0)
    return NULL;
  g = (int)(255 * (1 - fmin(o->fill, 1)) + 0.5);
  snprintf(grey, sizeof(grey), "#%02x%02x%02x", g, g, g);
  return grey;
}

static void
rounded(const struct object *o, double r)
{
  double       w = o->w / 2, h = o->h / 2;
  struct point side[4][2] = {
      {{o->c.x - w + r, o->c.y + h}, {o->c.x + w - r, o->c.y + h}},
      {{o->c.x - w + r, o->c.y - h}, {o->c.x + w - r, o->c.y - h}},
      {{o->c.x - w, o->c.y + h - r}, {o->c.x - w, o->c.y - h + r}},
      {{o->c.x + w, o->c.y + h - r}, {o->c.x + w, o->c.y - h + r}},
  };
  int i;

  for (i = 0; i < 4; i++) {
    int          sx = i == 1 || i == 2 ? 1 : -1, sy = i < 2 ? 1 : -1;
    struct point c = {o->c.x + sx * (w - r), o->c.y + sy * (h - r)};

    curve(o, c, r, r, atan2(sy, sx) - PI / 4, PI / 2);
    stroke(o, side[i], 2);
  }
}

/* a disc of diameter d whose left side is at p */
static void
disc(struct point p, double d)
{
  at(p);
  printf("\\D'C %.3fi'", d * unit);
  done();
}

/* the inside of a rounded box: a disc in each corner and two rectangles between them */
static void
fill_rounded(const struct object *o, double r)
{
  double       w = o->w / 2, h = o->h / 2;
  struct point across[4] = {
      {o->c.x - w, o->c.y + h - r},
      {o->c.x + w, o->c.y + h - r},
      {o->c.x + w, o->c.y - h + r},
      {o->c.x - w, o->c.y - h + r},
  };
  struct point upright[4] = {
      {o->c.x - w + r, o->c.y + h},
      {o->c.x + w - r, o->c.y + h},
      {o->c.x + w - r, o->c.y - h},
      {o->c.x - w + r, o->c.y - h},
  };
  int i;

  for (i = 0; i < 4; i++) {
    struct point left = {o->c.x + (i % 2 ? w - 2 * r : -w), o->c.y + (i < 2 ? h - r : r - h)};

    disc(left, 2 * r);
  }
  polygon(across, 4, 1);
  polygon(upright, 4, 1);
}

static void
box(const struct object *o)
{
  double w = o->w / 2, h = o->h / 2;
#if FEATURE_PIC_ROUNDED_BOX
  double r = fmin(o->rad, fmin(w, h));
#else
  double r = 0;
#endif
  struct point p[5] = {
      {o->c.x - w + o->xslant, o->c.y + h},
      {o->c.x + w + o->xslant, o->c.y + h + o->yslant},
      {o->c.x + w, o->c.y - h + o->yslant},
      {o->c.x - w, o->c.y - h},
  };

  p[4] = p[0];
  if (o->xslant || o->yslant) /* a box which leans has sharp corners */
    r = 0;
  if (inside(o)) {
    ink = inside(o);
    if (r > 0)
      fill_rounded(o, r);
    else
      polygon(p, 4, 1);
  }
  ink = o->stroke;
  if (o->invis)
    return;
  if (r > 0)
    rounded(o, r);
  else if (o->dashed || o->dotted)
    stroke(o, p, 5);
  else
    polygon(p, 4, 0);
}

static void
round_shape(const struct object *o)
{
  struct point left   = {o->c.x - o->w / 2, o->c.y};
  int          circle = o->kind == OBJ_CIRCLE;

  if (inside(o)) {
    ink = inside(o);
    at(left);
    if (circle)
      printf("\\D'C %.3fi'", o->w * unit);
    else
      printf("\\D'E %.3fi %.3fi'", o->w * unit, o->h * unit);
    done();
  }
  ink = o->stroke;
  if (o->invis)
    return;
  if (o->dashed || o->dotted) {
    curve(o, o->c, o->w / 2, o->h / 2, 0, 2 * PI);
    return;
  }
  at(left);
  if (circle)
    printf("\\D'c %.3fi'", o->w * unit);
  else
    printf("\\D'e %.3fi %.3fi'", o->w * unit, o->h * unit);
  done();
}

/* a head at tip, which comes from the side of from: solid, or two strokes with arrowhead 0 */
static void
head(const struct object *o, struct point tip, struct point from)
{
  double       len = hypot(tip.x - from.x, tip.y - from.y);
  double       ux, uy;
  struct point p[3], back;

  if (len <= 0)
    return;
  ux     = (tip.x - from.x) / len;
  uy     = (tip.y - from.y) / len;
  back.x = tip.x - ux * o->headht;
  back.y = tip.y - uy * o->headht;
  p[0]   = tip;
  p[1].x = back.x - uy * o->headwid / 2;
  p[1].y = back.y + ux * o->headwid / 2;
  p[2].x = back.x + uy * o->headwid / 2;
  p[2].y = back.y - ux * o->headwid / 2;
  if (o->solid_heads) {
    polygon(p, 3, 1);
  } else {
    segment(p[1], p[0]);
    segment(p[0], p[2]);
  }
}

static struct point
middle(struct point a, struct point b)
{
  struct point m = {(a.x + b.x) / 2, (a.y + b.y) / 2};

  return m;
}

/* a spline troff cannot dash is drawn as it draws one: from half way to half way past each point,
 * bent towards it, then straight to the end */
static void
dashed_spline(const struct object *o)
{
  int           n = 2, i, j;
  struct point *p = ereallocarray(NULL, (o->npath - 1) * STEPS + 2, sizeof(*p));

  n    = 0;
  p[0] = o->path[0];
  for (i = 1; i < o->npath - 1; i++) {
    struct point a = i == 1 ? o->path[0] : middle(o->path[i - 1], o->path[i]);
    struct point b = middle(o->path[i], o->path[i + 1]);

    for (j = 1; j <= STEPS; j++) {
      double t = (double)j / STEPS, u = 1 - t;

      p[++n].x = u * u * a.x + 2 * u * t * o->path[i].x + t * t * b.x;
      p[n].y   = u * u * a.y + 2 * u * t * o->path[i].y + t * t * b.y;
    }
  }
  p[++n] = o->path[o->npath - 1];
  stroke(o, p, n + 1);
  free(p);
}

static void
path(const struct object *o)
{
  int i;

  ink = o->stroke;
  if (o->invis)
    return;
  if (o->kind != OBJ_SPLINE || o->npath < 3) {
    stroke(o, o->path, o->npath);
  } else if (o->dashed || o->dotted) {
    dashed_spline(o);
  } else {
    at(o->path[0]);
    fputs("\\D'~", stdout);
    for (i = 1; i < o->npath; i++)
      delta(o->path[i - 1], o->path[i]);
    putchar('\'');
    done();
  }
  if (o->head_start)
    head(o, o->path[0], o->path[1]);
  if (o->head_end)
    head(o, o->path[o->npath - 1], o->path[o->npath - 2]);
}

static void
arc(const struct object *o)
{
  double turn = o->sweep < 0 ? -1 : 1;
  /* the point a head length before each end gives the head its direction */
  double back = o->rad > 0 ? turn * o->headht / o->rad : 0;

  ink = o->stroke;
  if (o->invis)
    return;
  curve(o, o->c, o->rad, o->rad, o->angle, o->sweep);
  if (o->head_start)
    head(o, o->start, oncircle(o->c, o->rad, o->rad, o->angle + back));
  if (o->head_end)
    head(o, o->end, oncircle(o->c, o->rad, o->rad, o->angle + o->sweep - back));
}

/* how far the strings of a line are turned, in degrees anticlockwise, never upside down */
static int
turn(const struct object *o)
{
  double a;

  if (!o->aligned || o->npath < 2)
    return 0;
  a = atan2(o->end.y - o->start.y, o->end.x - o->start.x) * 180 / PI;
  if (a > 90)
    a -= 180;
  else if (a <= -90)
    a += 180;
  return (int)lround(a);
}

/* the strings of an object, one under the other about its middle */
static void
texts(const struct object *o)
{
  int i, angle = turn(o);

  for (i = 0; i < o->ntext; i++) {
    const struct text *t = &o->text[i];
    /* lines below the middle of the whole, then above or below it when asked */
    double line = i - (o->ntext - 1) / 2.0 - 0.5 * t->vert;

    if (!*t->s)
      continue;
    printf("\\h'%.3fi'", px(o->c.x));
    if (o->stroke) /* the colour of the lines is that of the strings */
      printf(ROFF_OWN "m[" ROFF_MARK "%s]", o->stroke);
    if (angle)
      printf("\\v'%.3fi-1v'\\X'rotate %d'\\v'1v-%.3fi'", py(o->c.y), angle, py(o->c.y));
    if (!t->just)
      printf("\\h'-(\\w" DELIM "%s" DELIM "u/2u)'", t->s);
    else if (t->just > 0)
      printf("\\h'-\\w" DELIM "%s" DELIM "u'", t->s);
    printf("\\v'%.3fi-1v+%.2fv+0.3m'%s", py(o->c.y), line, t->s);
    if (angle)
      fputs("\\X'rotate 0'", stdout);
    if (o->stroke)
      fputs(ROFF_OWN "m[" ROFF_MARK "]", stdout);
    fputs("\n.sp -1\n", stdout);
  }
}

/* the weight of the lines which follow, in points; below 0 that of the type */
static void
weight(double points)
{
  printf("\\D't %.3fp'", points);
  fputs("\n.sp -1\n", stdout);
}

static void
objects(const struct scope *s)
{
  int i;

  for (i = 0; i < s->n; i++) {
    const struct object *o     = s->obj[i];
    int                  heavy = o->thick >= 0 && o->kind != OBJ_BLOCK && o->kind != OBJ_RAW;

    if (heavy)
      weight(o->thick);
    switch (o->kind) {
      case OBJ_BOX:
        box(o);
        break;
      case OBJ_CIRCLE:
      case OBJ_ELLIPSE:
        round_shape(o);
        break;
      case OBJ_ARC:
        arc(o);
        break;
      case OBJ_LINE:
      case OBJ_ARROW:
      case OBJ_SPLINE:
        path(o);
        break;
      case OBJ_BLOCK:
        objects(o->scope);
        break;
      case OBJ_RAW:
        puts(o->raw);
        break;
      default:
        break;
    }
    ink = NULL;
    if (heavy)
      weight(-1);
    texts(o);
  }
}

static void
widen(struct point *lo, struct point *hi, int *any, struct point p)
{
  if (!(*any)++)
    *lo = *hi = p;
  lo->x = fmin(lo->x, p.x);
  lo->y = fmin(lo->y, p.y);
  hi->x = fmax(hi->x, p.x);
  hi->y = fmax(hi->y, p.y);
}

static void
bounds(const struct scope *s, struct point *lo, struct point *hi, int *any)
{
  int i, j;

  for (i = 0; i < s->n; i++) {
    const struct object *o = s->obj[i];
    struct point         a = {
        o->c.x - o->w / 2 + fmin(o->xslant, 0), o->c.y - o->h / 2 + fmin(o->yslant, 0)
    };
    struct point b = {
        o->c.x + o->w / 2 + fmax(o->xslant, 0), o->c.y + o->h / 2 + fmax(o->yslant, 0)
    };

    if (o->scope) {
      bounds(o->scope, lo, hi, any);
      if (!o->ntext)
        continue;
    }
    if (o->kind == OBJ_MOVE || o->kind == OBJ_RAW)
      continue;
    if (o->kind == OBJ_ARC) { /* the part of the circle which is drawn */
      for (j = 0; j <= STEPS; j++)
        widen(lo, hi, any, oncircle(o->c, o->rad, o->rad, o->angle + o->sweep * j / STEPS));
      continue;
    }
    if (o->npath) {
      for (j = 0; j < o->npath; j++)
        widen(lo, hi, any, o->path[j]);
      continue;
    }
    widen(lo, hi, any, a);
    widen(lo, hi, any, b);
  }
}

/* draws s, shrunk when it is larger than asked for or than a page */
void
draw(const struct scope *s, double maxwidth, double maxheight)
{
  struct point lo = {0, 0}, hi = {0, 0};
  double       width, height, f = 1;
  int          any = 0;

  bounds(s, &lo, &hi, &any);
  unit   = 1 / variable("scale");
  width  = (hi.x - lo.x) * unit;
  height = (hi.y - lo.y) * unit;
  if (maxwidth > 0) /* a width asked for is the width, whatever it takes */
    f = width > 0 ? maxwidth / width : 1;
  else if (width > variable("maxpswid"))
    f = variable("maxpswid") / width;
  if (maxheight > 0 && height * f > maxheight)
    f = maxheight / height;
  else if (height * f > variable("maxpsht"))
    f = variable("maxpsht") / height;
  unit *= f;
  origin.x = lo.x;
  origin.y = hi.y;

  printf(".PS %.3fi %.3fi\n", height * f, width * f);
  puts(".br\n.nr " ROFF_MARK "u \\n(.u\n.nf");
  printf(".ne %.3fi+1v\n.rs\n", height * f);
  puts(".if n .sp"); /* the top line of a box on a terminal takes a row of its own */
  objects(s);
  printf(".sp %.3fi\n", height * f);
  puts(".if \\n(" ROFF_MARK "u .fi\n.br");
}
