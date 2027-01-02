/* see LICENSE file for copyright and license details */
/* expressions, strings and places. an expression and a place may begin alike, so one parser reads
 * both and says which it found */
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pic.h"

struct value {
  int            isplace;
  double         v;
  struct point   p;
  struct object *obj; /* the object which the place is, when it was only named */
};

static struct value value(void);

/* set while a place is read, where < and > close it and compare nothing */
static int inplace;

static const char *const kinds[NKINDS] = {
    [OBJ_BOX]     = "box",
    [OBJ_CIRCLE]  = "circle",
    [OBJ_ELLIPSE] = "ellipse",
    [OBJ_ARC]     = "arc",
    [OBJ_LINE]    = "line",
    [OBJ_ARROW]   = "arrow",
    [OBJ_SPLINE]  = "spline",
    [OBJ_MOVE]    = "move",
};

/* the names of the points of an object, and where each is from its middle in halves */
static const struct {
  const char *name;
  int         x, y;
} corners[] = {
    {"n", 0, 1},       {"s", 0, -1},    {"e", 1, 0},     {"w", -1, 0},    {"ne", 1, 1},
    {"nw", -1, 1},     {"se", 1, -1},   {"sw", -1, -1},  {"c", 0, 0},     {"center", 0, 0},
    {"t", 0, 1},       {"b", 0, -1},    {"r", 1, 0},     {"l", -1, 0},    {"top", 0, 1},
    {"bottom", 0, -1}, {"right", 1, 0}, {"left", -1, 0}, {"north", 0, 1}, {"south", 0, -1},
    {"east", 1, 0},    {"west", -1, 0},
};

static int
islinear(const struct object *o)
{
  return o->kind == OBJ_LINE || o->kind == OBJ_ARROW || o->kind == OBJ_SPLINE
         || o->kind == OBJ_MOVE;
}

/*
 * the corners are those documents written for other pic programs expect: .start and .end of what
 * is closed are its middle, .n .s .e and .w of a line are whichever of its ends is furthest that
 * way, its start when neither is, and a box which leans keeps the corners of one which does not
 */
struct point
corner(const struct object *o, const char *name)
{
  struct point p = o->c;
  size_t       i;
  int          x, y;
  double       f = 1, f0 = sqrt(0.5);

  if (!strcmp(name, "start") || !strcmp(name, "end")) {
    if (!islinear(o) && o->kind != OBJ_ARC)
      return o->c;
    return name[0] == 's' ? o->start : o->end;
  }
  for (i = 0; i < LEN(corners) && strcmp(corners[i].name, name); i++)
    ;
  if (i == LEN(corners))
    picerr("%s names no corner\n", name);
  x = corners[i].x;
  y = corners[i].y;
  if (islinear(o) && (x == 0) != (y == 0))
    return x * (o->end.x - o->start.x) + y * (o->end.y - o->start.y) > 0 ? o->end : o->start;
  /* the corners of what is round lie on its curve */
  if (x && y && (o->kind == OBJ_CIRCLE || o->kind == OBJ_ELLIPSE || o->kind == OBJ_ARC))
    f = f0;
  if (o->kind == OBJ_ARC) {
    p.x += x * o->rad * f;
    p.y += y * o->rad * f;
  } else if (islinear(o)) { /* a corner of the box which holds it, about the middle of that box */
    double lx = o->path[0].x, hx = lx, ly = o->path[0].y, hy = ly;
    int    j;

    for (j = 1; j < o->npath; j++) {
      lx = fmin(lx, o->path[j].x);
      hx = fmax(hx, o->path[j].x);
      ly = fmin(ly, o->path[j].y);
      hy = fmax(hy, o->path[j].y);
    }
    p.x = x > 0 ? hx : x < 0 ? lx : o->c.x;
    p.y = y > 0 ? hy : y < 0 ? ly : o->c.y;
  } else {
    /* a corner of a rounded box lies on its quarter circle */
    double in = x && y && o->kind == OBJ_BOX ? fmin(o->rad, fmin(o->w, o->h) / 2) * (1 - f0) : 0;

    p.x += x * (o->w / 2 * f - in);
    p.y += y * (o->h / 2 * f - in);
  }
  return p;
}

/* whether the next word counts objects: 2nd, `i'th or last */
static int
startsnth(void)
{
  return lex_peek()->type == T_NTH || lex_is("last") || lex_is("`") || lex_is("'");
}

/* nth [last] kind, counted in s */
static struct object *
counted(const struct scope *s)
{
  struct object *o;
  char          *text = NULL;
  int            nth = 1, last = 0, kind, i, seen = 0;

  if (lex_peek()->type == T_NTH) {
    struct token t = lex_next();

    nth = (int)t.num;
    free(t.s);
  } else if (lex_take("`") || lex_take("'")) {
    nth = (int)expression();
    lex_expect("'");
    lex_expect("th");
  }
  last = lex_take("last");
  if (lex_take("[")) {
    lex_expect("]");
    kind = OBJ_BLOCK;
  } else if (lex_peek()->type == T_STR) {
    kind = OBJ_TEXT;
    text = lex_next().s;
  } else {
    struct token t = lex_next();

    for (kind = 0; kind < NKINDS; kind++)
      if (kinds[kind] && !strcmp(kinds[kind], t.s))
        break;
    if (kind == NKINDS)
      picerr("%s is no kind of object\n", t.s);
    free(t.s);
  }
  if (text && !*text) { /* "" stands for any string */
    free(text);
    text = NULL;
  }
  for (i = 0; i < s->n; i++) {
    o = s->obj[last ? s->n - 1 - i : i];
    if (o->kind == (enum kind)kind && (!text || (o->ntext && !strcmp(o->text[0].s, text)))
        && ++seen == nth) {
      free(text);
      return o;
    }
  }
  picerr("there is no such %s\n", kind == OBJ_BLOCK ? "block" : text ? "text" : kinds[kind]);
  return NULL;
}

/* what is labelled inside a block, as in B.A.n: a label begins with a capital, a corner does not */
static struct object *
members(struct object *o)
{
  while (o->kind == OBJ_BLOCK && lex_is(".")) {
    struct token  dot = lex_next(), name = lex_next();
    struct label *l;

    if (name.type == T_NAME && isupper((unsigned char)name.s[0])
        && (l = label_find(o->scope, name.s)) && l->obj) {
      free(dot.s);
      free(name.s);
      o = l->obj;
      continue;
    }
    lex_unget(name);
    lex_unget(dot);
    break;
  }
  return o;
}

static int
islabel(const char *s)
{
  return isupper((unsigned char)s[0]) && strcmp(s, "Here");
}

struct object *
object_ref(void)
{
  struct token *t;

  if (startsnth())
    return members(counted(scope));
  t = lex_peek();
  if (t->type == T_NAME && islabel(t->s)) {
    struct label *l = label_find(scope, t->s);

    if (l && l->obj) {
      free(lex_next().s);
      return members(l->obj);
    }
  }
  return NULL;
}

static struct value
place(struct point p)
{
  struct value v = {1, 0, p, NULL};

  return v;
}

static struct value
scalar(double d)
{
  struct value v = {0, d, {0, 0}, NULL};

  return v;
}

/* one coordinate of a place, when .x or .y follows */
static struct value
coordinate(struct point p)
{
  struct token t, dot;

  if (!lex_is("."))
    return place(p);
  dot = lex_next();
  t   = lex_next();
  if (!strcmp(t.s, "x") || !strcmp(t.s, "y")) {
    struct value v = scalar(t.s[0] == 'x' ? p.x : p.y);

    free(t.s);
    free(dot.s);
    return v;
  }
  lex_unget(t);
  lex_unget(dot);
  return place(p);
}

/* what may follow an object: a corner, or one of its sizes */
static struct value
member(struct object *o)
{
  struct token t;
  struct value v;

  if (!lex_take(".")) {
    v     = place(o->c);
    v.obj = o;
    return v;
  }
  t = lex_next();
  if (!strcmp(t.s, "x"))
    v = scalar(o->c.x);
  else if (!strcmp(t.s, "y"))
    v = scalar(o->c.y);
  else if (!strcmp(t.s, "ht") || !strcmp(t.s, "height"))
    v = scalar(o->h);
  else if (!strcmp(t.s, "wid") || !strcmp(t.s, "width"))
    v = scalar(o->w);
  else if (!strcmp(t.s, "rad") || !strcmp(t.s, "radius"))
    v = scalar(o->rad);
  else
    v = coordinate(corner(o, t.s));
  free(t.s);
  return v;
}

/* "top of A" and "upper left of last box" name corners before the object */
static int
cornerbefore(struct value *v)
{
  static const struct {
    const char *word, *corner;
  } words[] = {
      {"top", "n"},
      {"bottom", "s"},
      {"left", "w"},
      {"right", "e"},
      {"north", "n"},
      {"south", "s"},
      {"west", "w"},
      {"east", "e"},
      {"upper", NULL},
      {"lower", NULL},
      {"start", "start"},
      {"end", "end"},
      {"center", "c"},
  };
  struct token  *t = lex_peek();
  struct object *o;
  const char    *name;
  char           both[3] = {0};
  size_t         i;

  if (t->type != T_NAME)
    return 0;
  for (i = 0; i < LEN(words) && strcmp(words[i].word, t->s); i++)
    ;
  if (i == LEN(words))
    return 0;
  free(lex_next().s);
  name = words[i].corner;
  if (!name) {
    struct token side = lex_next();

    if (strcmp(side.s, "left") && strcmp(side.s, "right"))
      picerr("%s is followed by left or right\n", words[i].word);
    both[0] = words[i].word[0] == 'u' ? 'n' : 's';
    both[1] = side.s[0] == 'r' ? 'e' : 'w';
    name    = both;
    free(side.s);
  }
  lex_expect("of");
  if (!(o = object_ref()))
    picerr("an object is wanted after of\n");
  *v = place(corner(o, name));
  return 1;
}

static double
number(struct value v)
{
  if (v.isplace)
    picerr("a number is wanted, not a place\n");
  return v.v;
}

/* an expression within parentheses, where < and > compare again */
static struct value
inner(void)
{
  int          was = inplace;
  struct value v;

  inplace = 0;
  v       = value();
  inplace = was;
  return v;
}

static const char *const functions[] = {
    "sin",
    "cos",
    "sqrt",
    "int",
    "atan2",
    "max",
    "min",
    "log",
    "exp",
    "rand",
#if FEATURE_PIC_SRAND
    "srand",
#endif
};

static int
isfunction(const char *s)
{
  size_t i;

  for (i = 0; i < LEN(functions); i++)
    if (!strcmp(functions[i], s))
      return 1;
  return 0;
}

static double
function(const char *name)
{
  static const struct {
    const char *name;
    double (*f)(double);
  } one[]  = {{"sin", sin}, {"cos", cos}, {"sqrt", sqrt}, {"int", trunc}, {"log", log10}};
  double a = 0, b = 0;
  size_t i;

  lex_expect("(");
  if (!lex_is(")"))
    a = number(inner());
  else if (strcmp(name, "rand"))
    picerr("%s takes a number\n", name);
  if (lex_take(","))
    b = number(inner());
  lex_expect(")");
  for (i = 0; i < LEN(one); i++)
    if (!strcmp(one[i].name, name))
      return one[i].f(a);
  if (!strcmp(name, "rand")) /* from 0 to 1, or a whole number from 1 to a */
    return a ? 1 + rand() % (int)a : rand() / (RAND_MAX + 1.0);
#if FEATURE_PIC_SRAND
  if (!strcmp(name, "srand")) {
    srand((unsigned int)a);
    return 0;
  }
#endif
  if (!strcmp(name, "atan2"))
    return atan2(a, b);
  if (!strcmp(name, "max"))
    return a > b ? a : b;
  if (!strcmp(name, "min"))
    return a < b ? a : b;
  return pow(10, a); /* exp */
}

/* two strings compared */
static struct value
comparison(const char *a)
{
  struct token op = lex_next();
  char        *b;
  int          equal;

  if (strcmp(op.s, "==") && strcmp(op.s, "!="))
    picerr("a string may only be compared with == or !=\n");
  b     = string();
  equal = !strcmp(a, b);
  free(b);
  equal = op.s[0] == '!' ? !equal : equal;
  free(op.s);
  return scalar(equal);
}

static struct value
primary(void)
{
  struct value   v;
  struct token   t;
  struct object *o;

  if (cornerbefore(&v))
    return v;
  if ((o = object_ref()))
    return member(o);
  t = lex_next();
  if (t.type == T_NUM) {
    v = scalar(t.num);
  } else if (t.type == T_STR) {
    v = comparison(t.s);
  } else if (!strcmp(t.s, "-")) {
    v = primary();
    if (v.isplace) {
      v.p.x = -v.p.x;
      v.p.y = -v.p.y;
    } else {
      v.v = -v.v;
    }
  } else if (!strcmp(t.s, "!")) {
    v = scalar(!number(primary()));
  } else if (!strcmp(t.s, "(")) {
    v = inner();
    if (lex_take(",")) { /* a pair of numbers, or the x of one place and the y of another */
      struct value w = inner();
      struct point p = {v.isplace ? v.p.x : v.v, w.isplace ? w.p.y : w.v};

      v = place(p);
    }
    lex_expect(")");
    if (v.isplace)
      v = coordinate(v.p);
  } else if (t.type == T_NAME && !strcmp(t.s, "Here")) {
    v = coordinate(here);
  } else if (t.type == T_NAME && isfunction(t.s)) {
    v = scalar(function(t.s));
  } else if (t.type == T_NAME && islabel(t.s)) {
    struct label *l = label_find(scope, t.s);

    if (!l)
      picerr("nothing is labelled %s\n", t.s);
    v = coordinate(l->at);
  } else if (t.type == T_NAME && defined(t.s)) {
    v = scalar(variable(t.s));
  } else {
    picerr("%s is not a number nor a place\n", t.s);
  }
  free(t.s);
  return v;
}

/* the operators from the loosest binding to the tightest */
enum { NOPS = 7 };

static const char *const levels[][NOPS] = {
    {"||"},
    {"&&"},
    {"==", "!=", "<", ">", "<=", ">="},
    {"+", "-"},
    {"*", "/", "%"},
    {"^"},
};

static double
apply(const char *op, double a, double b)
{
  switch (op[0]) {
    case '|':
      return a || b;
    case '&':
      return a && b;
    case '=':
      return a == b;
    case '!':
      return a != b;
    case '<':
      return op[1] ? a <= b : a < b;
    case '>':
      return op[1] ? a >= b : a > b;
    case '+':
      return a + b;
    case '-':
      return a - b;
    case '*':
      return a * b;
    case '^':
      return pow(a, b);
    default:
      if (!b)
        picerr("a division by zero\n");
      return op[0] == '/' ? a / b : fmod(a, b);
  }
}

static struct value
binary(size_t level)
{
  struct value a;

  if (level == LEN(levels))
    return primary();
  a = binary(level + 1);
  for (;;) {
    struct value b;
    const char  *op = NULL;
    size_t       i;

    for (i = 0; i < NOPS && levels[level][i]; i++)
      if (lex_peek()->type == T_OP && !strcmp(lex_peek()->s, levels[level][i]))
        op = levels[level][i];
    if (!op || (inplace && (!strcmp(op, "<") || !strcmp(op, ">"))))
      return a;
    free(lex_next().s);
    b     = binary(level + 1);
    a.obj = NULL;
    if (!a.isplace && !b.isplace) {
      a.v = apply(op, a.v, b.v);
    } else if ((op[0] == '+' || op[0] == '-') && a.isplace && b.isplace) {
      a.p.x = apply(op, a.p.x, b.p.x);
      a.p.y = apply(op, a.p.y, b.p.y);
    } else if ((op[0] == '+' || op[0] == '-') && a.isplace && lex_take(",")) {
      /* A + x, y */
      double y = number(binary(level + 1));

      a.p.x = apply(op, a.p.x, b.v);
      a.p.y = apply(op, a.p.y, y);
    } else if ((op[0] == '*' || op[0] == '/') && a.isplace && !b.isplace) {
      a.p.x = apply(op, a.p.x, b.v);
      a.p.y = apply(op, a.p.y, b.v);
    } else {
      picerr("%s does not join a place and a number\n", op);
    }
  }
}

static struct point
between(double f)
{
  struct point a, b, p;

  a = position();
  if (!lex_take("and"))
    lex_expect(",");
  b   = position();
  p.x = a.x + f * (b.x - a.x);
  p.y = a.y + f * (b.y - a.y);
  return p;
}

static struct value
value(void)
{
  struct value v = binary(0);

  if (!v.isplace) {
    if (lex_take("of")) { /* f of the way between A and B */
      lex_expect("the");
      lex_expect("way");
      lex_expect("between");
      return place(between(v.v));
    }
    if (lex_take("between"))
      return place(between(v.v));
  }
  return v;
}

double
expression(void)
{
  return number(value());
}

static struct point
read_position(struct object **obj)
{
  struct value v;
  struct point p;

  if (lex_take("<")) { /* <A, B> takes the x of A and the y of B */
    struct point a = position(), b;

    lex_expect(",");
    b = position();
    lex_expect(">");
    p.x = a.x;
    p.y = b.y;
    return p;
  }
  v = value();
  if (v.isplace) {
    if (obj)
      *obj = v.obj;
    return v.p;
  }
  if (lex_take("<")) { /* f <A, B> */
    p = between(v.v);
    lex_expect(">");
    return p;
  }
  lex_expect(",");
  p.x = v.v;
  p.y = expression();
  return p;
}

struct point
position_of(struct object **obj)
{
  int          was = inplace;
  struct point p;

  inplace = 1;
  p       = read_position(obj);
  inplace = was;
  return p;
}

struct point
position(void)
{
  return position_of(NULL);
}

void
printed(struct sbuf *sb)
{
  struct token *t = lex_peek();
  struct value  v;

  if (t->type == T_STR || (t->type == T_NAME && !strcmp(t->s, "sprintf"))) {
    char *s = string();

    if (!lex_is("==") && !lex_is("!=")) {
      sbuf_append(sb, s);
      free(s);
      return;
    }
    v = comparison(s);
    free(s);
  } else {
    v = value();
  }
  if (v.isplace)
    sbuf_printf(sb, "%g, %g", v.p.x, v.p.y);
  else
    sbuf_printf(sb, "%g", v.v);
}

int
startsexpression(void)
{
  struct token *t = lex_peek();

  if (t->type == T_NUM || t->type == T_NTH)
    return 1;
  if (t->type == T_OP)
    return !strcmp(t->s, "(") || !strcmp(t->s, "-") || !strcmp(t->s, "`") || !strcmp(t->s, "'");
  if (t->type != T_NAME)
    return 0;
  return isfunction(t->s) || defined(t->s) || isupper((unsigned char)t->s[0]);
}

/* writes f, whose conversions each take a number: *given once, or those which follow */
static void
format(struct sbuf *sb, const char *f, const double *given)
{
  while (*f) {
    const char *spec = f;
    char        one[32], out[128];

    if (*f != '%' || f[1] == '%') {
      sbuf_add(sb, *f);
      f += *f == '%' ? 2 : 1;
      continue;
    }
    f++;
    f += strspn(f, "-+ #0123456789.");
    if (!*f || !strchr("eEfgG", *f) || (size_t)(f - spec) + 2 > sizeof(one))
      picerr("sprintf takes only the conversions e, f and g\n");
    f++;
    memcpy(one, spec, f - spec);
    one[f - spec] = '\0';
    if (!given)
      lex_expect(",");
    snprintf(out, sizeof(out), one, given ? *given : expression());
    sbuf_append(sb, out);
  }
}

char *
formatted(const char *f, double v)
{
  struct sbuf sb;
  char       *s;

  sbuf_init(&sb);
  format(&sb, f, &v);
  s = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return s;
}

char *
string(void)
{
  struct sbuf  sb;
  struct token t;
  char        *s;

  if (!lex_take("sprintf")) {
    t = lex_next();
    if (t.type != T_STR)
      picerr("a string is wanted, not %s\n", t.s);
    return t.s;
  }
  lex_expect("(");
  t = lex_next();
  if (t.type != T_STR)
    picerr("sprintf takes a string first\n");
  sbuf_init(&sb);
  format(&sb, t.s, NULL);
  lex_expect(")");
  s = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  free(t.s);
  return s;
}
