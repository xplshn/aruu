/* the expression of #if, its macros already expanded. every value is as wide
   as the widest integer, signed or not */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"
#include "pp.h"

struct value_ {
  unsigned long long v;
  bool               u;
};

struct cursor {
  const struct token    *t, *end;
  const struct location *loc;
};

static const struct {
  enum tokenkind op;
  int            prec;
} binops[] = {
    {TLOR, 1},
    {TLAND, 2},
    {TBOR, 3},
    {TXOR, 4},
    {TBAND, 5},
    {TEQL, 6},
    {TNEQ, 6},
    {TLESS, 7},
    {TGREATER, 7},
    {TLEQ, 7},
    {TGEQ, 7},
    {TSHL, 8},
    {TSHR, 8},
    {TADD, 9},
    {TSUB, 9},
    {TMUL, 10},
    {TDIV, 10},
    {TMOD, 10},
};

static struct value_ ternary(struct cursor *, bool);

static enum tokenkind
peekop(struct cursor *c)
{
  return c->t < c->end ? c->t->kind : TEOF;
}

static struct value_
number(struct cursor *c, const char *s)
{
  struct value_ r = {0};
  char         *end;
  int           base = 0;

  if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B'))
    s += 2, base = 2;
  r.v = strtoull(s, &end, base);
  for (; *end; ++end) {
    if (*end == 'u' || *end == 'U')
      r.u = true;
    else if (*end != 'l' && *end != 'L')
      error(c->loc, "'%s' is not an integer in #if", s);
  }
  if (r.v >> 63)
    r.u = true;
  return r;
}

static struct value_
character(struct cursor *c, const char *s)
{
  struct value_  r = {0};
  uint_least32_t chr;
  bool           hexoct, ordinary = *s == '\'';
  int            n = 0;

  s = strchr(s, '\'') + 1;
  while (*s && *s != '\'') {
    s += decodechar(s, &chr, &hexoct, "character constant", (struct location *)c->loc);
    r.v = r.v << 8 | (chr & 0xff);
    if (!ordinary)
      r.v = chr;
    ++n;
  }
  if (ordinary && n == 1 && typechar.u.arith.issigned)
    r.v = (r.v ^ 0x80) - 0x80;
  return r;
}

static struct value_
unary(struct cursor *c, bool live)
{
  struct value_  r = {0};
  enum tokenkind k;

  if (c->t == c->end)
    error(c->loc, "#if expects a value");
  k = c->t->kind;
  switch (k) {
    case TNUMBER:
      return number(c, c->t++->lit);
    case TCHARCONST:
      return character(c, c->t++->lit);
    case TLPAREN:
      ++c->t;
      r = ternary(c, live);
      while (peekop(c) == TCOMMA) {
        ++c->t;
        r = ternary(c, live);
      }
      if (peekop(c) != TRPAREN)
        error(c->loc, "missing ')' in #if");
      ++c->t;
      return r;
    case TADD:
      ++c->t;
      return unary(c, live);
    case TSUB:
      ++c->t;
      r   = unary(c, live);
      r.v = -r.v;
      return r;
    case TBNOT:
      ++c->t;
      r   = unary(c, live);
      r.v = ~r.v;
      return r;
    case TLNOT:
      ++c->t;
      r   = unary(c, live);
      r.v = !r.v;
      r.u = false;
      return r;
    default:
      /* a name no macro defines is 0 */
      if (k >= TPPIDENT) {
        ++c->t;
        r.v = k == WORD_TRUE && ppstd >= 202311;
        return r;
      }
      error(c->loc, "'%s' is not a value in #if", ppspell(c->t));
  }
  /* error does not return */
  return r;
}

static struct value_
binary(struct cursor *c, int min, bool live)
{
  struct value_  a = unary(c, live), b;
  enum tokenkind op;
  long long      x, y;
  size_t         i;
  bool           u, rlive;

  for (;;) {
    op = peekop(c);
    for (i = 0; i < countof(binops) && binops[i].op != op; ++i)
      ;
    if (i == countof(binops) || binops[i].prec < min)
      return a;
    ++c->t;
    rlive = live && !(op == TLAND && !a.v) && !(op == TLOR && a.v);
    b     = binary(c, binops[i].prec + 1, rlive);
    u     = a.u || b.u;
    x = a.v, y = b.v;
    if ((op == TDIV || op == TMOD) && !b.v) {
      if (live)
        error(c->loc, "division by zero in #if");
      b.v = y = 1;
    }
    switch (op) {
      case TLOR:
        a.v = a.v || b.v, u = false;
        break;
      case TLAND:
        a.v = a.v && b.v, u = false;
        break;
      case TBOR:
        a.v |= b.v;
        break;
      case TXOR:
        a.v ^= b.v;
        break;
      case TBAND:
        a.v &= b.v;
        break;
      case TEQL:
        a.v = a.v == b.v, u = false;
        break;
      case TNEQ:
        a.v = a.v != b.v, u = false;
        break;
      case TLESS:
        a.v = u ? a.v < b.v : x < y, u = false;
        break;
      case TGREATER:
        a.v = u ? a.v > b.v : x > y, u = false;
        break;
      case TLEQ:
        a.v = u ? a.v <= b.v : x <= y, u = false;
        break;
      case TGEQ:
        a.v = u ? a.v >= b.v : x >= y, u = false;
        break;
      case TSHL:
        a.v = b.v < 64 ? a.v << b.v : 0, u = a.u;
        break;
      case TSHR:
        u   = a.u;
        a.v = b.v >= 64 ? 0 : u ? a.v >> b.v : (unsigned long long)(x >> b.v);
        break;
      case TADD:
        a.v += b.v;
        break;
      case TSUB:
        a.v -= b.v;
        break;
      case TMUL:
        a.v *= b.v;
        break;
      case TDIV:
        /* the one quotient that does not fit */
        a.v = u ? a.v / b.v : y == -1 ? -a.v : (unsigned long long)(x / y);
        break;
      case TMOD:
        a.v = u ? a.v % b.v : y == -1 ? 0 : (unsigned long long)(x % y);
        break;
      default:
        break;
    }
    a.u = u;
  }
}

static struct value_
ternary(struct cursor *c, bool live)
{
  struct value_ a = binary(c, 1, live), b, d;

  if (peekop(c) != TQUESTION)
    return a;
  ++c->t;
  /* "a ?: b" gives a when it is true */
  b = peekop(c) == TCOLON ? a : ternary(c, live && a.v);
  if (peekop(c) != TCOLON)
    error(c->loc, "missing ':' in #if");
  ++c->t;
  d   = ternary(c, live && !a.v);
  a   = a.v ? b : d;
  a.u = b.u || d.u;
  return a;
}

static struct value_
evaluate(struct token *t, size_t n, const struct location *loc)
{
  struct cursor c = {t, t + n, loc};
  struct value_ r;

  r = ternary(&c, true);
  if (c.t != c.end)
    error(loc, "missing operator before '%s' in #if", ppspell(c.t));
  return r;
}

bool
ppcondition(struct token *t, size_t n, const struct location *loc)
{
  return evaluate(t, n, loc).v != 0;
}

unsigned long long
ppcount(struct token *t, size_t n, const struct location *loc)
{
  struct value_ r = evaluate(t, n, loc);

  if (!r.u && r.v >> 63)
    error(loc, "a count cannot be negative");
  return r.v;
}
