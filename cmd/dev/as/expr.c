/* the symbols and the expressions, with the precedence gas gives operators */

#include "as.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

struct Symbol         *symbols;
static struct Symbol **symtail = &symbols;
static struct Table    table;

struct Symbol *
symbol_find(const struct Name *name)
{
  return table.count ? table_get(&table, name) : NULL;
}

static struct Symbol *
symbol_new(const struct Name *name)
{
  struct Symbol *s = calloc_or_die(sizeof(*s));

  s->name    = name;
  s->binding = BIND_DEFAULT;
  *symtail   = s;
  symtail    = &s->next;
  return s;
}

struct Symbol *
symbol_get(const struct Name *name)
{
  struct Symbol *s = symbol_find(name);

  if (!s) {
    if (!table.entries)
      table_init(&table);
    s = symbol_new(name);
    table_put(&table, name, s);
  }
  return s;
}

void
symbol_file(const struct Name *name)
{
  struct Symbol *s = symbol_new(name);

  s->type    = TYPE_FILE;
  s->binding = BIND_LOCAL;
  s->defined = 1;
}

struct Symbol *
symbol_here(void)
{
  struct Symbol *s = symbol_new(alloc_cname(".L\001"));

  symbol_label(s);
  return s;
}

struct Symbol *
symbol_numbered(long number, int which)
{
  static struct {
    long number, count;
  }     *local;
  static size_t n, cap;
  char          name[48];
  size_t        i;

  for (i = 0; i < n && local[i].number != number; ++i)
    ;
  if (i == n) {
    if (n == cap) {
      cap   = cap ? 2 * cap : 16;
      local = realloc_or_die(local, cap * sizeof(*local));
    }
    local[n].number  = number;
    local[n++].count = 0;
  }
  if (which == NUMBERED_DEFINE)
    ++local[i].count;
  if (which == NUMBERED_BEFORE && !local[i].count)
    as_error("no %ld: label before here", number);
  snprintf(name, sizeof(name), ".L%ld\002%ld", number,
           local[i].count + (which == NUMBERED_AFTER));
  return symbol_get(alloc_name(name, NULL, 1));
}

void
symbol_set(struct Symbol *s, struct Expr *e)
{
  struct Value v;

  if (s->defined && !s->equ) {
    as_error("%.*s is already a label", NAMES(s->name));
    return;
  }
  /* a number is taken now, so that i = i + 1 counts */
  if (expr_value(e, &v, 0) && !v.add && !v.sub)
    e = expr_number(v.num);
  s->equ     = e;
  s->defined = 1;
}

int
is_name_start(int c)
{
  return isalpha(c) || c == '_' || c == '.' || c == '$' || (c & 0x80);
}

int
is_name_char(int c)
{
  return is_name_start(c) || isdigit(c);
}

const char *
skip_space(const char *p)
{
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\f')
    ++p;
  return p;
}

const struct Name *
read_name(const char **pp)
{
  const char *p = *pp, *start = p;

  if (*p == '"') {
    for (start = ++p; *p && *p != '"'; ++p)
      if (*p == '\\' && p[1])
        ++p;
    if (*p != '"' || p == start)
      return NULL;
    *pp = p + 1;
    return alloc_name(start, p, 1);
  }
  if (!is_name_start((unsigned char)*p))
    return NULL;
  while (is_name_char((unsigned char)*p))
    ++p;
  *pp = p;
  return alloc_name(start, p, 1);
}

struct Expr *
expr_number(int64_t v)
{
  struct Expr *e = calloc_or_die(sizeof(*e));

  e->op  = E_NUM;
  e->num = v;
  return e;
}

static int
apply(enum ExprOp op, int64_t a, int64_t b, int64_t *v)
{
  uint64_t x = a, y = b;

  switch (op) {
    case E_ADD:
      *v = x + y;
      break;
    case E_SUB:
      *v = x - y;
      break;
    case E_MUL:
      *v = x * y;
      break;
    case E_DIV:
    case E_MOD:
      if (!b || (b == -1 && a == INT64_MIN))
        return 0;
      *v = op == E_DIV ? a / b : a % b;
      break;
    case E_SHL:
      *v = y < 64 ? x << y : 0;
      break;
    case E_SHR:
      *v = y < 64 ? x >> y : 0;
      break;
    case E_AND:
      *v = x & y;
      break;
    case E_OR:
      *v = x | y;
      break;
    case E_XOR:
      *v = x ^ y;
      break;
    case E_ORNOT:
      *v = x | ~y;
      break;
    case E_NEG:
      *v = -x;
      break;
    case E_NOT:
      *v = ~x;
      break;
    case E_LNOT:
      *v = !x;
      break;
    /* gas makes a true comparison all ones */
    case E_EQ:
      *v = -(a == b);
      break;
    case E_NE:
      *v = -(a != b);
      break;
    case E_LT:
      *v = -(a < b);
      break;
    case E_GT:
      *v = -(a > b);
      break;
    case E_LE:
      *v = -(a <= b);
      break;
    case E_GE:
      *v = -(a >= b);
      break;
    case E_LAND:
      *v = a && b;
      break;
    case E_LOR:
      *v = a || b;
      break;
    default:
      return 0;
  }
  return 1;
}

static int
value(const struct Expr *e, struct Value *v, int laid_out, int depth)
{
  struct Value l, r;

  *v = (struct Value){0};
  switch (e->op) {
    case E_NUM:
      v->num = e->num;
      return 1;
    case E_SYM:
      /* a global or weak alias of a symbol stays itself, it may be replaced */
      if (e->sym->equ && (e->sym->binding <= BIND_LOCAL || e->sym->equ->op == E_NUM)) {
        if (depth > 64)
          return 0;
        return value(e->sym->equ, v, laid_out, depth + 1);
      }
      v->add = e->sym;
      return 1;
    default:
      break;
  }
  if (!value(e->l, &l, laid_out, depth) || (e->r && !value(e->r, &r, laid_out, depth)))
    return 0;
  if (!e->r)
    r = (struct Value){0};
  if (e->op == E_SUB) {
    struct Symbol *t = r.add;

    r.add = r.sub;
    r.sub = t;
    r.num = -(uint64_t)r.num;
  } else if (e->op != E_ADD) {
    if (l.add || l.sub || r.add || r.sub)
      return 0;
    return apply(e->op, l.num, r.num, &v->num);
  }
  if ((l.add && r.add) || (l.sub && r.sub))
    return 0;
  v->add = l.add ? l.add : r.add;
  v->sub = l.sub ? l.sub : r.sub;
  v->num = (uint64_t)l.num + r.num;
  if (v->add && v->sub && v->add->section && v->add->section == v->sub->section
      && (laid_out || v->add->frag == v->sub->frag)) {
    v->num += laid_out ? symbol_address(v->add) - symbol_address(v->sub)
                       : v->add->off - v->sub->off;
    v->add = v->sub = NULL;
  } else if (v->add == v->sub) {
    v->add = v->sub = NULL;
  }
  return 1;
}

int
expr_value(const struct Expr *e, struct Value *v, int laid_out)
{
  return value(e, v, laid_out, 0);
}

int
expr_constant(const struct Expr *e, int64_t *n)
{
  struct Value v;

  if (!e || !value(e, &v, 0, 0) || v.add || v.sub)
    return 0;
  *n = v.num;
  return 1;
}

struct Expr *
expr_new(enum ExprOp op, struct Expr *l, struct Expr *r)
{
  struct Expr *e = calloc_or_die(sizeof(*e));
  int64_t      n;

  e->op = op;
  e->l  = l;
  e->r  = r;
  if (expr_constant(e, &n)) {
    e->op  = E_NUM;
    e->num = n;
  }
  return e;
}

struct Expr *
expr_symbol(struct Symbol *s)
{
  struct Expr *e;

  /* a number is the one it has here, whatever .set says later */
  if (s->equ && s->equ->op == E_NUM)
    return expr_number(s->equ->num);
  e             = calloc_or_die(sizeof(*e));
  e->op         = E_SYM;
  e->sym        = s;
  s->referenced = 1;
  return e;
}

/* the value of 'c, '\n or 'c' */
static int
character(const char **pp)
{
  static const char from[] = "ntrfbv0", to[] = "\n\t\r\f\b\v";
  const char       *p = *pp + 1, *k;
  int               c = (unsigned char)*p++;

  if (c == '\\' && *p) {
    k = strchr(from, *p);
    c = k ? (unsigned char)to[k - from] : (unsigned char)*p;
    ++p;
  }
  if (*p == '\'')
    ++p;
  *pp = p;
  return c;
}

static struct Expr *binary(const char **, int);

int expr_registers;

static struct Expr *
primary(const char **pp)
{
  const char        *p = skip_space(*pp);
  const struct Name *name;
  struct Expr       *e;
  char              *end;
  uint64_t           n;
  int                base = 10;

  switch (*p) {
    case '(':
      ++p;
      if (!(e = binary(&p, 0)))
        return NULL;
      p = skip_space(p);
      if (*p != ')') {
        as_error("missing )");
        return NULL;
      }
      *pp = p + 1;
      return e;
    case '-':
    case '~':
    case '!':
    case '+':
      *pp = p + 1;
      if (!(e = primary(pp)))
        return NULL;
      return *p == '+' ? e : expr_new(*p == '-' ? E_NEG : *p == '~' ? E_NOT : E_LNOT, e, NULL);
    case '\'':
      *pp = p;
      return expr_number(character(pp));
    case '%': {
      uint64_t h = 0xcbf29ce484222325u;

      if (!expr_registers)
        break;
      for (p = skip_space(p + 1); isalnum((unsigned char)*p); ++p)
        h = (h ^ (uint64_t)tolower((unsigned char)*p)) * 0x100000001b3u;
      *pp = p;
      return expr_number(h);
    }
    default:
      break;
  }
  if (isdigit((unsigned char)*p)) {
    const char *q = p;

    while (isdigit((unsigned char)*q))
      ++q;
    if ((*q == 'b' || *q == 'f') && !is_name_char((unsigned char)q[1])) {
      *pp = q + 1;
      return expr_symbol(symbol_numbered(strtol(p, NULL, 10),
                                       *q == 'b' ? NUMBERED_BEFORE : NUMBERED_AFTER));
    }
    if (p[0] == '0' && (p[1] | 32) == 'x') {
      base = 16;
    } else if (p[0] == '0' && (p[1] | 32) == 'b') {
      base = 2;
      p += 2;
    } else if (p[0] == '0') {
      base = 8;
    }
    n = strtoull(p, &end, base);
    /* c suffixes reach here through shared headers */
    while (*end == 'u' || *end == 'U' || *end == 'l' || *end == 'L')
      ++end;
    if (end == p || is_name_char((unsigned char)*end)) {
      as_error("bad number");
      return NULL;
    }
    *pp = end;
    return expr_number(n);
  }
  if (!(name = read_name(&p))) {
    as_error("expression expected at '%s'", p);
    return NULL;
  }
  *pp = p;
  if (name->bytes == 1 && name->chars[0] == '.')
    return expr_symbol(symbol_here());
  return expr_symbol(symbol_get(name));
}

/* the operator at p and how tightly it binds, 0 if there is none */
static int
binary_op(const char *p, enum ExprOp *op, int *len)
{
  static const struct {
    const char *text;
    enum ExprOp op;
    int         level;
  } ops[] = {
      {"||", E_LOR, 1},   {"&&", E_LAND, 2}, {"==", E_EQ, 3},   {"!=", E_NE, 3},
      {"<>", E_NE, 3},    {"<=", E_LE, 3},   {">=", E_GE, 3},   {"<<", E_SHL, 5},
      {">>", E_SHR, 5},   {"+", E_ADD, 3},   {"-", E_SUB, 3},   {"<", E_LT, 3},
      {">", E_GT, 3},     {"|", E_OR, 4},    {"&", E_AND, 4},   {"^", E_XOR, 4},
      {"!", E_ORNOT, 4},  {"*", E_MUL, 5},   {"/", E_DIV, 5},   {"%", E_MOD, 5},
  };

  for (size_t i = 0; i < ARRAY_SIZE(ops); ++i)
    if (strncmp(p, ops[i].text, strlen(ops[i].text)) == 0) {
      *op  = ops[i].op;
      *len = strlen(ops[i].text);
      return ops[i].level;
    }
  return 0;
}

static struct Expr *
binary(const char **pp, int min)
{
  struct Expr *e = primary(pp), *r;
  const char  *p;
  enum ExprOp  op;
  int          level, len;

  while (e) {
    p     = skip_space(*pp);
    level = binary_op(p, &op, &len);
    if (!level || level <= min)
      break;
    *pp = p + len;
    if (!(r = binary(pp, level)))
      return NULL;
    e = expr_new(op, e, r);
  }
  return e;
}

struct Expr *
expr_read(const char **pp)
{
  return binary(pp, 0);
}

int
expr_absolute(const char **pp, int64_t *n)
{
  struct Expr *e = expr_read(pp);

  if (!e)
    return 0;
  if (!expr_constant(e, n)) {
    as_error("a number is needed here");
    return 0;
  }
  return 1;
}
