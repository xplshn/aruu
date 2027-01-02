/* see LICENSE file for copyright and license details */
/* the statements of a picture and the objects they make */
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pic.h"

/* what a loop may not pass, the parts a line may have and the words of a line of copied data */
enum { LOOPS = 100000, SEGMENTS = 256, WORDS = 9 };

struct scope *scope;
struct point  here;
int           direction;
int           unsafe;

/* the variables which size what is drawn, in inches: scale multiplies them */
static const struct {
  const char *name;
  double      v;
} sizes[] = {
    {"arcrad", 0.25},
    {"arrowht", 0.1},
    {"arrowwid", 0.05},
    {"boxht", 0.5},
#if FEATURE_PIC_ROUNDED_BOX
    {"boxrad", 0},
#endif
    {"boxwid", 0.75},
    {"circlerad", 0.25},
    {"dashwid", 0.05},
    {"ellipseht", 0.5},
    {"ellipsewid", 0.75},
    {"lineht", 0.5},
    {"linewid", 0.5},
    {"moveht", 0.5},
    {"movewid", 0.5},
    {"textht", 0},
    {"textwid", 0},
};

/* and those which scale leaves as they are */
static const struct {
  const char *name;
  double      v;
} plain[] = {
    {"scale", 1},
    {"fillval", 0.5},
#if FEATURE_PIC_THICKNESS
    {"linethick", -1},
#endif
    {"arrowhead", 1},
    {"maxpswid", 8.5},
    {"maxpsht", 11},
};

static const char *const directions[] = {"right", "up", "left", "down"};

static const double dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};

/* variables */

static struct var *
var_in(const struct scope *s, const char *name)
{
  int i;

  for (i = 0; i < s->nvar; i++)
    if (!strcmp(s->var[i].name, name))
      return &s->var[i];
  return NULL;
}

static struct var *
var_find(const char *name)
{
  const struct scope *s;
  struct var         *v;

  for (s = scope; s; s = s->up)
    if ((v = var_in(s, name)))
      return v;
  return NULL;
}

int
defined(const char *name)
{
  return var_find(name) != NULL;
}

double
variable(const char *name)
{
  struct var *v = var_find(name);

  if (!v)
    picerr("%s has no value\n", name);
  return v->v;
}

static void
set(struct scope *s, const char *name, double value)
{
  struct var *v = var_in(s, name);

  if (!v) {
    s->var  = ereallocarray(s->var, s->nvar + 1, sizeof(s->var[0]));
    v       = &s->var[s->nvar++];
    v->name = estrdup(name);
  }
  v->v = value;
}

/* a new scale resizes what is drawn */
static void
rescale(double scale)
{
  size_t i;

  for (i = 0; i < LEN(sizes); i++)
    set(scope, sizes[i].name, sizes[i].v * scale);
}

void
assign(const char *name, double value, int outer)
{
  struct var *v;

  if (outer) { /* := changes a variable where it is */
    if (!(v = var_find(name)))
      picerr("%s has no value to change\n", name);
    v->v = value;
    return;
  }
  set(scope, name, value);
  if (!strcmp(name, "scale"))
    rescale(value);
}

/* the value every variable, or one, begins with */
static void
defaults(const char *name)
{
  size_t i;

  for (i = 0; i < LEN(plain); i++)
    if (!name || !strcmp(plain[i].name, name)) {
      set(scope, plain[i].name, plain[i].v);
      if (name)
        return;
    }
  for (i = 0; i < LEN(sizes); i++)
    if (!name || !strcmp(sizes[i].name, name))
      set(scope, sizes[i].name, sizes[i].v * variable("scale"));
}

/* labels and objects */

struct label *
label_find(const struct scope *s, const char *name)
{
  for (; s; s = s->up) {
    int i;

    for (i = s->nlabel - 1; i >= 0; i--)
      if (!strcmp(s->label[i].name, name))
        return &s->label[i];
  }
  return NULL;
}

static void
label_set(const char *name, struct object *obj, struct point at)
{
  struct label *l;
  int           i;

  for (i = 0; i < scope->nlabel && strcmp(scope->label[i].name, name); i++)
    ;
  if (i == scope->nlabel) {
    scope->label = ereallocarray(scope->label, scope->nlabel + 1, sizeof(scope->label[0]));
    scope->label[scope->nlabel++].name = estrdup(name);
  }
  l      = &scope->label[i];
  l->obj = obj;
  l->at  = obj ? obj->c : at;
}

static struct object *
object_new(enum kind kind)
{
  struct object *o = ecalloc(1, sizeof(*o));

  o->kind                = kind;
  o->fill                = -1;
  o->thick               = -1;
  scope->obj             = ereallocarray(scope->obj, scope->n + 1, sizeof(scope->obj[0]));
  scope->obj[scope->n++] = o;
  return o;
}

static void
move_by(struct point *p, double x, double y)
{
  p->x += x;
  p->y += y;
}

static void
move_object(struct object *o, double x, double y)
{
  int j;

  move_by(&o->c, x, y);
  move_by(&o->start, x, y);
  move_by(&o->end, x, y);
  for (j = 0; j < o->npath; j++)
    move_by(&o->path[j], x, y);
}

/* moves a block and all that is in it */
static void
translate(struct scope *s, double x, double y)
{
  int i;

  for (i = 0; i < s->n; i++) {
    move_object(s->obj[i], x, y);
    if (s->obj[i]->scope)
      translate(s->obj[i]->scope, x, y);
  }
  for (i = 0; i < s->nlabel; i++)
    move_by(&s->label[i].at, x, y);
}

static void
widen(struct point *lo, struct point *hi, int *any, struct point a)
{
  if (!(*any)++)
    *lo = *hi = a;
  lo->x = fmin(lo->x, a.x);
  lo->y = fmin(lo->y, a.y);
  hi->x = fmax(hi->x, a.x);
  hi->y = fmax(hi->y, a.y);
}

/* the box which holds the objects of s */
static void
extent(const struct scope *s, struct point *lo, struct point *hi, int *any)
{
  int i, j;

  for (i = 0; i < s->n; i++) {
    const struct object *o = s->obj[i];
    struct point         a = {o->c.x - o->w / 2, o->c.y - o->h / 2};
    struct point         b = {o->c.x + o->w / 2, o->c.y + o->h / 2};

    if (o->kind == OBJ_MOVE || o->kind == OBJ_RAW)
      continue;
    for (j = 0; j < o->npath; j++)
      widen(lo, hi, any, o->path[j]);
    if (!o->npath) {
      widen(lo, hi, any, a);
      widen(lo, hi, any, b);
    }
  }
}

/* attributes */

struct segment {
  struct point to; /* where it ends, or how far it goes */
  int          absolute, moved;
};

struct attributes {
  double w, h, rad, fill, dash, thick, xslant, yslant, chop_start, chop_end;
  int    has_w, has_h, has_rad, has_thick, dashed, dotted, invis, cw, ccw, same, chops, aligned;
  int    head_start, head_end, heads, has_begin;

  int          has_at, has_from, has_with, dir;
  struct point at, from, with_at;
  struct point begin;    /* the last of from and at */
  char         with[64]; /* a corner, or a label and a corner; empty for a point with_at */

  struct segment seg[SEGMENTS];
  int            nseg;

  struct text *text;
  int          ntext;
  char        *stroke, *shade;
};

static struct attributes *
attributes_new(void)
{
  struct attributes *a = ecalloc(1, sizeof(*a));

  a->dir  = -1;
  a->fill = -1;
  return a;
}

static struct segment *
segment(struct attributes *a, int another)
{
  if (!a->nseg || another) {
    if (a->nseg == SEGMENTS)
      picerr("a line has more than %d parts\n", SEGMENTS);
    memset(&a->seg[a->nseg++], 0, sizeof(a->seg[0]));
  }
  return &a->seg[a->nseg - 1];
}

/* whether the part of the line being described already says where it ends */
static int
moved(const struct attributes *a)
{
  return a->nseg && a->seg[a->nseg - 1].moved;
}

static int
absolute(const struct attributes *a)
{
  return a->nseg && a->seg[a->nseg - 1].absolute;
}

/* a distance along dir joins the part of the line being described */
static void
along(struct attributes *a, int dir, double d)
{
  struct segment *s = segment(a, absolute(a));

  s->to.x += dx[dir] * d;
  s->to.y += dy[dir] * d;
  s->moved = 1;
  a->dir   = dir;
}

static void
add_text(struct attributes *a, char *s)
{
  a->text = ereallocarray(a->text, a->ntext + 1, sizeof(a->text[0]));
  memset(&a->text[a->ntext], 0, sizeof(a->text[0]));
  a->text[a->ntext++].s = s;
}

static int
ends(void)
{
  struct token *t = lex_peek();

  return t->type == T_END || t->type == T_SEP || t->type == T_RAW
         || (t->type == T_OP && (!strcmp(t->s, "}") || !strcmp(t->s, "]")));
}

/* the length a line of this kind has when none is given, along dir */
static double
stretch(enum kind kind, int dir)
{
  if (kind == OBJ_MOVE)
    return variable(dir % 2 ? "moveht" : "movewid");
  return variable(dir % 2 ? "lineht" : "linewid");
}

static int
direction_of(const char *s)
{
  int i;

  for (i = 0; i < 4; i++)
    if (!strcmp(directions[i], s))
      return i;
  return -1;
}

/* the value of an attribute which may be left out */
static double
optional(double fallback)
{
  return startsexpression() ? expression() : fallback;
}

#if FEATURE_PIC_COLOR
static void
replace(char **s, char *with)
{
  free(*s);
  *s = with;
}
#endif

/* with .sw, with .A.n or with (x, y) */
static void
with(struct attributes *a)
{
  struct token c;

  a->has_with = 1;
  a->with[0]  = '\0';
  if (!lex_take(".")) {
    c = lex_next();
    if (c.type != T_NAME) { /* a point from the middle of the object */
      lex_unget(c);
      a->with_at = position();
      return;
    }
  } else {
    c = lex_next();
  }
  for (;;) {
    strlcat(a->with, c.s, sizeof(a->with));
    free(c.s);
    if (!lex_take("."))
      return;
    strlcat(a->with, ".", sizeof(a->with));
    c = lex_next();
  }
}

/* the words which give an object one length */
static int
size_attribute(struct attributes *a, const char *w)
{
  if (!strcmp(w, "ht") || !strcmp(w, "height")) {
    a->h     = expression();
    a->has_h = 1;
  } else if (!strcmp(w, "wid") || !strcmp(w, "width")) {
    a->w     = expression();
    a->has_w = 1;
  } else if (!strcmp(w, "rad") || !strcmp(w, "radius")) {
    a->rad     = expression();
    a->has_rad = 1;
  } else if (!strcmp(w, "diam") || !strcmp(w, "diameter")) {
    a->rad     = expression() / 2;
    a->has_rad = 1;
#if FEATURE_PIC_THICKNESS
  } else if (!strcmp(w, "thick") || !strcmp(w, "thickness")) {
    a->thick     = expression();
    a->has_thick = 1;
#endif
#if FEATURE_PIC_SLANT
  } else if (!strcmp(w, "xslanted")) {
    a->xslant = expression();
  } else if (!strcmp(w, "yslanted")) {
    a->yslant = expression();
#endif
  } else {
    return 0;
  }
  return 1;
}

/* the words which say where an object is or goes */
static int
place_attribute(struct attributes *a, const char *w)
{
  struct segment *s;

  if (!strcmp(w, "from")) {
    a->from      = position();
    a->has_from  = 1;
    a->begin     = a->from;
    a->has_begin = 1;
  } else if (!strcmp(w, "to")) {
    s           = segment(a, moved(a));
    s->to       = position();
    s->absolute = s->moved = 1;
  } else if (!strcmp(w, "by")) {
    struct point p = position();

    s = segment(a, absolute(a));
    move_by(&s->to, p.x, p.y);
    s->moved = 1;
  } else if (!strcmp(w, "then")) {
    segment(a, moved(a));
  } else if (!strcmp(w, "at")) {
    a->at        = position();
    a->has_at    = 1;
    a->begin     = a->at;
    a->has_begin = 1;
  } else if (!strcmp(w, "with")) {
    with(a);
  } else if (!strcmp(w, "chop")) {
    double d = optional(variable("circlerad"));

    if (a->chops++)
      a->chop_end = d;
    else
      a->chop_start = a->chop_end = d;
  } else {
    return 0;
  }
  return 1;
}

/* the words which say how an object is drawn */
static int
style_attribute(struct attributes *a, const char *w)
{
  if (!strcmp(w, "dashed") || !strcmp(w, "dotted")) {
    a->dashed = w[1] == 'a';
    a->dotted = !a->dashed;
    a->dash   = optional(variable("dashwid"));
  } else if (!strcmp(w, "invis") || !strcmp(w, "invisible")) {
    a->invis = 1;
  } else if (!strcmp(w, "solid")) {
    a->dashed = a->dotted = 0;
  } else if (!strcmp(w, "fill")
#if FEATURE_PIC_SPELLINGS
             || !strcmp(w, "filled")
#endif
  ) {
    a->fill = optional(variable("fillval"));
#if FEATURE_PIC_COLOR
  } else if (!strcmp(w, "color") || !strcmp(w, "colour") || !strcmp(w, "colored")
             || !strcmp(w, "coloured")) {
    replace(&a->stroke, string());
    replace(&a->shade, estrdup(a->stroke));
  } else if (!strcmp(w, "outline") || !strcmp(w, "outlined")) {
    replace(&a->stroke, string());
  } else if (!strcmp(w, "shaded")) {
    replace(&a->shade, string());
#endif
  } else if (!strcmp(w, "same")) {
    a->same = 1;
  } else if (!strcmp(w, "cw")) {
    a->cw = 1;
  } else if (!strcmp(w, "ccw")) {
    a->ccw = 1;
#if FEATURE_PIC_ALIGNED
  } else if (!strcmp(w, "aligned")) {
    a->aligned = 1;
#endif
  } else {
    return 0;
  }
  return 1;
}

/* where the string before stands */
static int
text_attribute(struct attributes *a, const char *w)
{
  int just = 0, vert = 0;

  if (!strcmp(w, "ljust"))
    just = -1;
  else if (!strcmp(w, "rjust"))
    just = 1;
  else if (!strcmp(w, "above"))
    vert = 1;
  else if (!strcmp(w, "below"))
    vert = -1;
  else if (strcmp(w, "center")
#if FEATURE_PIC_SPELLINGS
           && strcmp(w, "centre")
#endif
  )
    return 0;
  if (!a->ntext)
    picerr("%s follows no string\n", w);
  if (just || !vert)
    a->text[a->ntext - 1].just = just;
  if (vert)
    a->text[a->ntext - 1].vert = vert;
  return 1;
}

/* one word of the description of an object */
static void
attribute(struct attributes *a, enum kind kind)
{
  struct token *t = lex_peek();
  struct token  w;
  int           dir;

  if (t->type == T_STR || (t->type == T_NAME && !strcmp(t->s, "sprintf"))) {
    add_text(a, string());
    return;
  }
  if (t->type == T_OP && (!strcmp(t->s, "->") || !strcmp(t->s, "<-") || !strcmp(t->s, "<->"))) {
    w             = lex_next();
    a->head_start = w.s[0] == '<';
    a->head_end   = w.s[strlen(w.s) - 1] == '>';
    a->heads      = 1;
    free(w.s);
    return;
  }
  if (startsexpression()) { /* a bare number goes the way the picture does */
    along(a, direction, expression());
    return;
  }
  w = lex_next();
  if ((dir = direction_of(w.s)) >= 0)
    along(a, dir, optional(stretch(kind, dir)));
  else if (!size_attribute(a, w.s) && !place_attribute(a, w.s) && !style_attribute(a, w.s)
           && !text_attribute(a, w.s))
    picerr("%s describes nothing\n", w.s);
  free(w.s);
}

static void
attributes(struct attributes *a, enum kind kind)
{
  while (!ends())
    attribute(a, kind);
}

static const struct object *
previous(enum kind kind)
{
  int i;

  for (i = scope->n - 2; i >= 0; i--)
    if (scope->obj[i]->kind == kind)
      return scope->obj[i];
  return NULL;
}

/* the point of a block which with names: one of its corners, or of a label in it */
static struct point
within(const struct object *o, char *name)
{
  char *dot = strchr(name, '.');

  if (o->scope && isupper((unsigned char)name[0])) {
    struct label *l;

    if (dot)
      *dot++ = '\0';
    if (!(l = label_find(o->scope, name)))
      picerr("nothing in the block is labelled %s\n", name);
    if (!l->obj)
      return l->at;
    return dot ? within(l->obj, dot) : l->obj->c;
  }
  return corner(o, name);
}

static void
ends_of(struct object *o)
{
  double length = direction % 2 ? o->h : o->w;

  o->start.x = o->c.x - dx[direction] * length / 2;
  o->start.y = o->c.y - dy[direction] * length / 2;
  o->end.x   = o->c.x + dx[direction] * length / 2;
  o->end.y   = o->c.y + dy[direction] * length / 2;
}

/* how far the point which with names is from where it has to be */
static struct point
offset(struct object *o, struct attributes *a)
{
  struct point target = a->has_at ? a->at : here;
  struct point p      = o->c;

  if (a->has_with) {
    if (a->with[0])
      p = within(o, a->with);
    else
      move_by(&p, a->with_at.x, a->with_at.y);
  }
  target.x -= p.x;
  target.y -= p.y;
  return target;
}

/* places a shape: where at or with puts it, else after what came before */
static void
closed(struct object *o, struct attributes *a)
{
  if (a->has_at || a->has_with) {
    struct point by;

    o->c.x = o->c.y = 0;
    ends_of(o);
    by = offset(o, a);
    move_by(&o->c, by.x, by.y);
  } else {
    double length = direction % 2 ? o->h : o->w;

    o->c.x = here.x + dx[direction] * length / 2;
    o->c.y = here.y + dy[direction] * length / 2;
  }
  ends_of(o);
  here = o->end;
}

static void
shorten(struct point *from, struct point to, double d)
{
  double len = hypot(to.x - from->x, to.y - from->y);

  if (len > 0) {
    from->x += (to.x - from->x) / len * d;
    from->y += (to.y - from->y) / len * d;
  }
}

/* the parts of a line: those described, or those of the one before it with same */
static void
segments(const struct object *o, struct attributes *a)
{
  const struct object *same = a->same && !a->nseg ? previous(o->kind) : NULL;
  int                  i;

  if (same) {
    for (i = 1; i < same->npath; i++) {
      struct segment *s = segment(a, 1);

      s->to.x  = same->path[i].x - same->path[i - 1].x;
      s->to.y  = same->path[i].y - same->path[i - 1].y;
      s->moved = 1;
    }
  }
  if (!a->nseg)
    along(a, direction, stretch(o->kind, direction));
  /* a part which nothing was said of goes on as the picture does */
  for (i = 0; i < a->nseg; i++)
    if (!a->seg[i].moved) {
      a->seg[i].to.x = dx[direction] * stretch(o->kind, direction);
      a->seg[i].to.y = dy[direction] * stretch(o->kind, direction);
    }
}

static void
lines(struct object *o, struct attributes *a)
{
  struct point p  = a->has_begin && !a->has_with ? a->begin : here;
  struct point lo = {0, 0}, hi = {0, 0};
  int          i, any          = 0;

  segments(o, a);
  o->path    = ereallocarray(NULL, a->nseg + 1, sizeof(o->path[0]));
  o->path[0] = p;
  for (i = 0; i < a->nseg; i++) {
    if (a->seg[i].absolute)
      p = a->seg[i].to;
    else
      move_by(&p, a->seg[i].to.x, a->seg[i].to.y);
    o->path[i + 1] = p;
  }
  o->npath = a->nseg + 1;
  if (a->chops) { /* each end along the part it belongs to, as that was before either moved */
    struct point first = o->path[0];

    shorten(&o->path[0], o->path[1], a->chop_start);
    shorten(&o->path[o->npath - 1], o->npath == 2 ? first : o->path[o->npath - 2], a->chop_end);
  }
  o->start = o->path[0];
  o->end   = o->path[o->npath - 1];
  here     = o->end; /* a chopped line is gone on from where it was cut */
  /* its size is that of the box which holds it, its middle lies between its ends */
  for (i = 0; i < o->npath; i++)
    widen(&lo, &hi, &any, o->path[i]);
  o->w   = hi.x - lo.x;
  o->h   = hi.y - lo.y;
  o->c.x = (o->start.x + o->end.x) / 2;
  o->c.y = (o->start.y + o->end.y) / 2;
  if (a->dir >= 0)
    direction = a->dir;
  if (a->has_with) {
    struct point by = offset(o, a);

    move_object(o, by.x, by.y);
    here = o->end;
  }
}

/* an arc turns a quarter circle to the left, or to the right with cw */
static void
arc(struct object *o, struct attributes *a)
{
  struct point from = a->has_from ? a->from : here, to;
  double       r    = a->has_rad ? a->rad : variable("arcrad");
  int          turn = a->cw ? -1 : 1;
  int          i;

  for (i = 0; i < a->nseg && !a->seg[i].absolute; i++)
    ;
  if (i < a->nseg) { /* its ends are given, and the middle follows from them */
    double mx, my, half, off, ux, uy;

    to   = a->seg[i].to;
    mx   = (from.x + to.x) / 2;
    my   = (from.y + to.y) / 2;
    half = hypot(to.x - from.x, to.y - from.y) / 2;
    if (half <= 0)
      picerr("an arc begins where it ends\n");
    if (r < half) /* the smallest circle which holds both ends */
      r = half;
    off    = sqrt(fmax(r * r - half * half, 0)) * turn;
    ux     = (to.x - from.x) / (2 * half);
    uy     = (to.y - from.y) / (2 * half);
    o->c.x = mx - uy * off;
    o->c.y = my + ux * off;
    if (a->has_at)
      o->c = a->at;
    r = hypot(from.x - o->c.x, from.y - o->c.y);
  } else {
    int side = (direction + (turn > 0 ? 1 : 3)) % 4;

    o->c.x = a->has_at ? a->at.x : from.x + dx[side] * r;
    o->c.y = a->has_at ? a->at.y : from.y + dy[side] * r;
    if (a->has_at) {
      from.x = o->c.x - dx[side] * r;
      from.y = o->c.y - dy[side] * r;
    }
    to.x      = o->c.x + dx[direction] * r;
    to.y      = o->c.y + dy[direction] * r;
    direction = side;
  }
  o->rad   = r;
  o->angle = atan2(from.y - o->c.y, from.x - o->c.x);
  o->sweep = atan2(to.y - o->c.y, to.x - o->c.x) - o->angle;
  while (o->sweep <= 0)
    o->sweep += 2 * PI;
  if (turn < 0)
    o->sweep -= 2 * PI;
  o->start = from;
  o->end   = to;
  o->w = o->h = 2 * r;
  here        = to;
}

static void
sizes_of(struct object *o, const struct attributes *a)
{
  const struct object *same = a->same ? previous(o->kind) : NULL;

  switch (o->kind) {
    case OBJ_BOX:
      o->w = variable("boxwid");
      o->h = variable("boxht");
#if FEATURE_PIC_ROUNDED_BOX
      o->rad = variable("boxrad");
#endif
      break;
    case OBJ_CIRCLE:
      o->rad = variable("circlerad");
      o->w = o->h = 2 * o->rad;
      break;
    case OBJ_ELLIPSE:
      o->w = variable("ellipsewid");
      o->h = variable("ellipseht");
      break;
    case OBJ_TEXT:
      o->w = variable("textwid");
      o->h = variable("textht");
      break;
    default:
      break;
  }
  if (same && o->kind != OBJ_ARC) {
    o->w   = same->w;
    o->h   = same->h;
    o->rad = same->rad;
  }
  if (a->has_w)
    o->w = a->w;
  if (a->has_h)
    o->h = a->h;
  if (a->has_rad) {
    o->rad = a->rad;
    if (o->kind == OBJ_CIRCLE)
      o->w = o->h = 2 * a->rad;
  } else if (o->kind == OBJ_CIRCLE && (a->has_w || a->has_h)) {
    o->w = o->h = a->has_w ? a->w : a->h;
    o->rad      = o->w / 2;
  }
}

/* gives the object what was said of it, which takes the strings of the attributes */
static void
dress(struct object *o, struct attributes *a)
{
  sizes_of(o, a);
  o->xslant = a->xslant;
  o->yslant = a->yslant;
  o->dashed = a->dashed;
  o->dotted = a->dotted;
  o->dash   = a->dash;
  o->invis  = a->invis;
  o->fill   = a->fill;
#if FEATURE_PIC_THICKNESS
  o->thick = a->has_thick ? a->thick : variable("linethick");
#endif
  o->stroke      = a->stroke;
  o->shade       = a->shade;
  o->aligned     = a->aligned;
  o->headwid     = variable("arrowwid");
  o->headht      = variable("arrowht");
  o->solid_heads = variable("arrowhead") != 0;
  o->head_start  = a->head_start;
  o->head_end    = a->head_end || (o->kind == OBJ_ARROW && !a->heads);
  o->text        = a->text;
  o->ntext       = a->ntext;
}

static struct object *
shape(enum kind kind, char *text)
{
  struct attributes *a = attributes_new();
  struct object     *o;

  if (text)
    add_text(a, text);
  attributes(a, kind);
  o = object_new(kind);
  dress(o, a);
  switch (kind) {
    case OBJ_LINE:
    case OBJ_ARROW:
    case OBJ_SPLINE:
    case OBJ_MOVE:
      lines(o, a);
      break;
    case OBJ_ARC:
      arc(o, a);
      break;
    default:
      if (a->nseg && !a->has_at && !a->has_with) { /* box right 1 goes there first */
        move_by(&here, a->seg[0].to.x, a->seg[0].to.y);
        direction = a->dir >= 0 ? a->dir : direction;
      }
      closed(o, a);
      break;
  }
  free(a);
  return o;
}

static struct object *
block(void)
{
  struct scope      *outer = scope, *inner = ecalloc(1, sizeof(*inner));
  struct point       was = here, lo = {0, 0}, hi = {0, 0};
  struct attributes *a;
  struct object     *o;
  int                dir = direction, any = 0;

  inner->up = outer;
  scope     = inner;
  here.x = here.y = 0;
  statements("]");
  lex_expect("]");
  extent(inner, &lo, &hi, &any);
  scope     = outer;
  here      = was;
  direction = dir;

  a = attributes_new();
  attributes(a, OBJ_BLOCK);
  o = object_new(OBJ_BLOCK);
  dress(o, a);
  o->scope = inner;
  o->w     = hi.x - lo.x;
  o->h     = hi.y - lo.y;
  /* its objects are put about 0, where its corners are found before it has a place */
  translate(inner, -(lo.x + hi.x) / 2, -(lo.y + hi.y) / 2);
  closed(o, a);
  translate(inner, o->c.x, o->c.y);
  free(a);
  return o;
}

/* statements */

static void
body(const char *text)
{
  lex_push(text, 1);
  statements(NULL);
  lex_pop();
}

static void
loop(void)
{
  struct token name = lex_next();
  double       v, to, by = 1;
  int          times = 0, count = 0;
  char        *text;

  lex_expect("=");
  v = expression();
  lex_expect("to");
  to = expression();
  if (lex_take("by")) {
    times = lex_take("*");
    by    = expression();
  }
  lex_expect("do");
  text = lex_body();
  if (times && by <= 0)
    picerr("a loop which multiplies needs a factor above 0\n");
  for (; by < 0 && !times ? v >= to - 1e-9 : v <= to + 1e-9; v = times ? v * by : v + by) {
    if (++count > LOOPS)
      picerr("a loop goes on for more than %d times\n", LOOPS);
    assign(name.s, v, 0);
    body(text);
    v = variable(name.s);
  }
  free(text);
  free(name.s);
}

static void
branch(void)
{
  int   yes = expression() != 0;
  char *text;

  lex_expect("then");
  text = lex_body();
  if (yes)
    body(text);
  free(text);
  if (lex_take("else")) {
    text = lex_body();
    if (!yes)
      body(text);
    free(text);
  }
}

/* the words of a line of data, which body sees as $1 to $9 */
static void
data_line(struct sbuf *sb, const char *text, char *line)
{
  char *args[WORDS], *save = NULL, *w;
  int   n = 0;

  for (w = strtok_r(line, " \t", &save); w && n < WORDS; w = strtok_r(NULL, " \t", &save))
    args[n++] = w;
  if (!n)
    return;
  lex_apply(sb, text, args, n);
  sbuf_add(sb, '\n');
}

/* copy "file" thru body until "word": body once for each line of the file, or of what follows */
static void
thru(const char *path)
{
  char       *name = lex_name(), *text, *until = NULL, *line = NULL;
  const char *macro;
  size_t      size = 0;
  struct sbuf sb;
  FILE       *f = NULL;

  if (name) {
    if (!(macro = lex_macro(name)))
      picerr("%s is not a macro\n", name);
    text = estrdup(macro);
    free(name);
  } else {
    text = lex_body();
  }
  if (lex_take("until")) {
    until = string();
    free(lex_rawline()); /* the rest of this line */
  }
  if (path && !(f = fopen(path, "r")))
    picerr("%s cannot be read\n", path);
  sbuf_init(&sb);
  for (;;) {
    ssize_t len = 0;

    if (f) {
      if ((len = getline(&line, &size, f)) < 0)
        break;
      if (len && line[len - 1] == '\n')
        line[len - 1] = '\0';
    } else {
      free(line);
      if (!(line = lex_rawline()))
        break;
    }
    if (until && !strncmp(line, until, strlen(until)))
      break;
    data_line(&sb, text, line);
  }
  if (f) {
    if (ferror(f))
      picerr("%s cannot be read\n", path);
    fclose(f);
  }
  lex_push(sbuf_buf(&sb), 0);
  sbuf_done(&sb);
  free(line);
  free(until);
  free(text);
}

static void
copy(void)
{
  char *path = lex_peek()->type == T_STR ? string() : NULL;

  if (lex_take("thru"))
    thru(path);
  else if (path)
    lex_file(path);
  else
    picerr("copy takes the name of a file, or thru\n");
  free(path);
}

/* print and command say their arguments, to the standard error or to troff */
static char *
words(void)
{
  struct sbuf sb;
  char       *s;

  sbuf_init(&sb);
  while (!ends())
    printed(&sb);
  s = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return s;
}

static void
raw(char *text)
{
  struct object *o = object_new(OBJ_RAW);

  o->raw = text;
}

static void
shell(void)
{
  char *command = lex_body();

  if (!unsafe) {
    weprintf("sh is run only with -U\n");
  } else {
    if (fflush(stdout) == EOF)
      eprintf("write the picture:");
    if (system(command))
      weprintf("sh: %s did not succeed\n", command);
  }
  free(command);
}

static struct object *
object_statement(void)
{
  static const struct {
    const char *name;
    enum kind   kind;
  } shapes[] = {
      {"box", OBJ_BOX},
      {"circle", OBJ_CIRCLE},
      {"ellipse", OBJ_ELLIPSE},
      {"arc", OBJ_ARC},
      {"line", OBJ_LINE},
      {"arrow", OBJ_ARROW},
      {"spline", OBJ_SPLINE},
      {"move", OBJ_MOVE},
  };
  struct token *t = lex_peek();
  size_t        i;

  if (t->type == T_STR || (t->type == T_NAME && !strcmp(t->s, "sprintf")))
    return shape(OBJ_TEXT, string());
  if (lex_take("[")) /* a block */
    return block();
#if FEATURE_PIC_PLOT
  if (lex_take("plot")) { /* a number as a string */
    double v = expression();
    char  *f = lex_peek()->type == T_STR ? string() : estrdup("%g");
    char  *s = formatted(f, v);

    free(f);
    return shape(OBJ_TEXT, s);
  }
#endif
  for (i = 0; i < LEN(shapes); i++)
    if (lex_take(shapes[i].name))
      return shape(shapes[i].kind, NULL);
  return NULL;
}

/* a name which begins with a capital labels an object or a place, any other is a variable */
static void
named(const struct token *name)
{
  struct object *o;

  if (isupper((unsigned char)name->s[0])) {
    lex_expect(":");
    while (lex_peek()->type == T_SEP)
      free(lex_next().s);
    if ((o = object_statement())) {
      label_set(name->s, o, o->c);
    } else {
      struct point p = position_of(&o); /* or an object made before */

      label_set(name->s, o, p);
    }
  } else if (lex_take("=")) {
    assign(name->s, expression(), 0);
#if FEATURE_PIC_SCOPED_ASSIGN
  } else if (lex_take(":=")) {
    assign(name->s, expression(), 1);
#endif
  } else {
    picerr("%s begins no statement\n", name->s);
  }
}

/* { what is moved within is moved back } */
static void
group(void)
{
  struct point was = here;
  int          d   = direction;

  statements("}");
  lex_expect("}");
  here      = was;
  direction = d;
}

static void
define(int keep)
{
  char *name = lex_name();

  if (!name)
    picerr("a macro needs a name\n");
  lex_define(name, keep ? lex_body() : NULL);
  free(name);
}

static void
reset(void)
{
  if (ends()) {
    defaults(NULL);
    return;
  }
  while (!ends()) {
    struct token t = lex_next();

    if (strcmp(t.s, ","))
      defaults(t.s);
    free(t.s);
  }
}

static void
statement(void)
{
  struct token t;
  int          dir;

  if (object_statement())
    return;
  if (lex_take("{")) {
    group();
    return;
  }
  t = lex_next();
  if (t.type == T_RAW) {
    raw(t.s);
    return;
  }
  if (t.type != T_NAME)
    picerr("%s begins no statement\n", t.s);
  if ((dir = direction_of(t.s)) >= 0) {
    direction = dir;
  } else if (!strcmp(t.s, "define")) {
    define(1);
  } else if (!strcmp(t.s, "undef")) {
    define(0);
  } else if (!strcmp(t.s, "for")) {
    loop();
  } else if (!strcmp(t.s, "if")) {
    branch();
  } else if (!strcmp(t.s, "copy")) {
    copy();
  } else if (!strcmp(t.s, "print")) {
    char *s = words();

    fprintf(stderr, "%s\n", s);
    free(s);
#if FEATURE_PIC_COMMAND
  } else if (!strcmp(t.s, "command")) {
    raw(words());
#endif
  } else if (!strcmp(t.s, "reset")) {
    reset();
  } else if (!strcmp(t.s, "sh")) {
    shell();
#if FEATURE_PIC_FIGNAME
  } else if (!strcmp(t.s, "figname")) {
    free(words());
    weprintf("figname names a box of TeX, and this pic writes troff\n");
#endif
  } else {
    named(&t);
  }
  free(t.s);
}

void
statements(const char *until)
{
  for (;;) {
    struct token *t = lex_peek();

    if (t->type == T_END || (until && t->type == T_OP && !strcmp(t->s, until)))
      return;
    if (t->type == T_SEP) {
      free(lex_next().s);
      continue;
    }
    statement();
  }
}

/* the variables of the last picture, which the next one goes on with */
static struct var *kept;
static int         nkept;

/* the objects of the description which lex_push was given */
struct scope *
picture(void)
{
  struct scope *s = ecalloc(1, sizeof(*s));

  scope   = s;
  s->var  = kept;
  s->nvar = nkept;
  if (!kept) {
    set(s, "scale", 1);
    defaults(NULL);
  }
  here.x = here.y = 0;
  direction       = 0;
  statements(NULL);
  return s;
}

static void
object_free(struct object *o)
{
  int i;

  for (i = 0; i < o->ntext; i++)
    free(o->text[i].s);
  free(o->text);
  free(o->path);
  free(o->raw);
  free(o->stroke);
  free(o->shade);
  if (o->scope)
    picture_free(o->scope);
  free(o);
}

void
picture_free(struct scope *s)
{
  int i;

  for (i = 0; i < s->n; i++)
    object_free(s->obj[i]);
  for (i = 0; i < s->nlabel; i++)
    free(s->label[i].name);
  if (s->up) {
    for (i = 0; i < s->nvar; i++)
      free(s->var[i].name);
    free(s->var);
  } else {
    kept  = s->var;
    nkept = s->nvar;
  }
  free(s->obj);
  free(s->label);
  free(s);
}
