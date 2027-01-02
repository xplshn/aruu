/* statements: labels, assignments, conditionals, macros and repeats. what
 * is left is a directive or an instruction */

#include "as.h"
#include "directives.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

struct Param {
  char *name, *def;
  int   required, vararg;
};

struct Macro {
  char         *name, *body;
  struct Param *param;
  int           nparam, line;
  const char   *file;
};

struct Text {
  char  *s;
  size_t n, cap;
};

struct Cond {
  uint8_t taking; /* statements are run */
  uint8_t done;   /* a branch has been taken, or none may be */
};

#define COND_MAX 64

static struct Table macros;
static struct Cond  conds[COND_MAX];
static int          ncond;

static void
append(struct Text *t, const char *s, size_t n)
{
  if (t->n + n + 1 > t->cap) {
    t->cap = 2 * (t->n + n) + 64;
    t->s   = realloc_or_die(t->s, t->cap);
  }
  memcpy(t->s + t->n, s, n);
  t->n += n;
  t->s[t->n] = 0;
}

static char *
copy(const char *s, size_t n)
{
  struct Text t = {0};

  append(&t, s, n);
  return t.s;
}

static int
word_is(const char *s, const char *word)
{
  size_t n = strlen(word);

  return strncmp(s, word, n) == 0 && !is_name_char((unsigned char)s[n]);
}

/* reads up to the directive that closes a block, counting inner ones */
static char *
block(const char *const *opens, const char *close, const char *also)
{
  struct Text t = {0};
  char       *s;
  int         depth = 0, sep;

  append(&t, "", 0);
  while ((s = source_next(&sep))) {
    const char *p = skip_space(s);
    char        c = sep;

    for (const char *const *o = opens; *o; ++o)
      if (word_is(p, *o))
        ++depth;
    if ((word_is(p, close) || (also && word_is(p, also))) && !depth--)
      return t.s;
    append(&t, s, strlen(s));
    append(&t, &c, 1);
  }
  as_error("%s expected", close);
  return t.s;
}

/* one argument of a macro call. parentheses and quotes keep it together, and
 * so do blanks around an operator */
static char *
argument(const char **pp, int rest)
{
  struct Text t     = {0};
  const char *p     = skip_space(*pp);
  int         depth = 0;

  append(&t, "", 0);
  if (rest) {
    append(&t, p, strlen(p));
    *pp = p + strlen(p);
    return t.s;
  }
  if (*p == '"') {
    for (++p; *p && *p != '"'; ++p) {
      if (*p == '\\' && p[1] == '"')
        ++p;
      append(&t, p, 1);
    }
    *pp = *p ? p + 1 : p;
    return t.s;
  }
  while (*p) {
    if (*p == '(' || *p == '[') {
      ++depth;
    } else if (*p == ')' || *p == ']') {
      --depth;
    } else if (!depth && *p == ',') {
      break;
    } else if (!depth && (*p == ' ' || *p == '\t')) {
      const char *q = skip_space(p);

      if (!*q || *q == ',')
        break;
      if (!(t.n && strchr("+-*/|&^<>=!~", t.s[t.n - 1])) && !strchr("+-*/|&^<>=!", *q))
        break;
      p = q;
      continue;
    } else if (*p == '\'') {
      /* a character constant may be a blank or a comma */
      append(&t, p++, 1);
      if (*p == '\\' && p[1])
        append(&t, p++, 1);
      if (*p)
        append(&t, p++, 1);
      if (*p == '\'')
        append(&t, p++, 1);
      continue;
    } else if (*p == '"') {
      do
        append(&t, p++, 1);
      while (*p && *p != '"');
      if (!*p)
        break;
    }
    append(&t, p++, 1);
  }
  *pp = p;
  return t.s;
}

/* steps over the comma or blanks between arguments */
static const char *
separator(const char *p)
{
  p = skip_space(p);
  return *p == ',' ? skip_space(p + 1) : p;
}

/* body with each \name replaced by its value */
static void
substitute(
    struct Text *out, const char *body, char *const *names, char *const *values, int n, long count
)
{
  for (const char *p = body; *p;) {
    const char *q;
    int         i;
    size_t      len;

    if (*p != '\\') {
      append(out, p++, 1);
      continue;
    }
    if (p[1] == '(' && p[2] == ')') {
      p += 3;
      continue;
    }
    if (p[1] == '@' && count >= 0) {
      char number[24];

      append(out, number, snprintf(number, sizeof(number), "%ld", count));
      p += 2;
      continue;
    }
    for (q = p + 1; isalnum((unsigned char)*q) || *q == '_' || *q == '$'; ++q)
      ;
    len = q - p - 1;
    for (i = 0; i < n; ++i)
      if (strlen(names[i]) == len && memcmp(names[i], p + 1, len) == 0)
        break;
    if (i < n) {
      append(out, values[i], strlen(values[i]));
      p = q;
    } else {
      /* an escape of a string, or a name of an outer macro */
      append(out, p++, 1);
      if (*p == '\\')
        append(out, p++, 1);
    }
  }
}

static void
define(const char *p)
{
  static const char *const opens[] = {".macro", NULL};
  struct Loc               at      = source_loc();
  struct Macro            *m       = calloc_or_die(sizeof(*m));
  const struct Name       *name    = read_name(&p);

  if (!name) {
    as_error(".macro needs a name");
    free(m);
    return;
  }
  m->name = copy(name->chars, name->bytes);
  p       = separator(p);
  while (*p) {
    struct Param       param = {0};
    const struct Name *n     = read_name(&p);

    if (!n) {
      as_error("bad parameter of .macro %s", m->name);
      break;
    }
    param.name = copy(n->chars, n->bytes);
    if (*p == ':') {
      ++p;
      if (strncmp(p, "req", 3) == 0) {
        param.required = 1;
        p += 3;
      } else if (strncmp(p, "vararg", 6) == 0) {
        param.vararg = 1;
        p += 6;
      }
    }
    p = skip_space(p);
    if (*p == '=') {
      ++p;
      param.def = argument(&p, 0);
    }
    p                     = separator(p);
    m->param              = realloc_or_die(m->param, (m->nparam + 1) * sizeof(*m->param));
    m->param[m->nparam++] = param;
  }
  m->file = at.file;
  m->line = at.line + 1;
  m->body = block(opens, ".endm", ".endmacro");
  if (!macros.entries)
    table_init(&macros);
  if (table_get(&macros, name))
    as_error("macro %s is already defined", m->name);
  else
    table_put(&macros, name, m);
}

static void
call(const struct Macro *m, const char *p)
{
  static long count;
  char      **names  = calloc_or_die((m->nparam + 1) * sizeof(*names));
  char      **values = calloc_or_die((m->nparam + 1) * sizeof(*values));
  struct Text out    = {0};
  int         next   = 0;

  p = skip_space(p);
  while (*p) {
    const char *q = p;
    int         i = -1;

    /* name=value binds by name */
    if (is_name_start((unsigned char)*q)) {
      const struct Name *n = read_name(&q);

      q = skip_space(q);
      if (n && *q == '=' && q[1] != '=')
        for (int k = 0; k < m->nparam; ++k)
          if (strlen(m->param[k].name) == (size_t)n->bytes
              && memcmp(m->param[k].name, n->chars, n->bytes) == 0)
            i = k;
    }
    if (i >= 0)
      p = skip_space(q + 1);
    else
      i = next++;
    if (i >= m->nparam) {
      as_error("too many arguments to %s", m->name);
      break;
    }
    free(values[i]);
    values[i] = argument(&p, m->param[i].vararg);
    p         = separator(p);
  }
  for (int i = 0; i < m->nparam; ++i) {
    names[i] = m->param[i].name;
    if (!values[i] || !*values[i]) {
      free(values[i]);
      values[i] = copy(
          m->param[i].def ? m->param[i].def : "", m->param[i].def ? strlen(m->param[i].def) : 0
      );
      if (m->param[i].required && !*values[i])
        as_error("%s needs an argument for %s", m->name, m->param[i].name);
    }
  }
  append(&out, "", 0);
  substitute(&out, m->body, names, values, m->nparam, count++);
  source_text(out.s, m->file, m->line);
  for (int i = 0; i < m->nparam; ++i)
    free(values[i]);
  free(values);
  free(names);
}

static const char *const repeats[] = {".rept", ".irp", ".irpc", NULL};

#define REPEAT_MAX (16 * 1024 * 1024)

static void
repeat(const char *p)
{
  struct Loc  at  = source_loc();
  struct Text out = {0};
  char       *body;
  int64_t     n;

  if (!expr_absolute(&p, &n))
    n = 0;
  body = block(repeats, ".endr", NULL);
  append(&out, "", 0);
  for (size_t len = strlen(body); n > 0 && len; --n) {
    if (out.n + len > REPEAT_MAX) {
      as_error(".rept expands to too much");
      break;
    }
    append(&out, body, len);
  }
  free(body);
  source_text(out.s, at.file, at.line + 1);
}

/* .irp name, a, b and .irpc name, ab */
static void
iterate(const char *p, int chars)
{
  struct Loc         at  = source_loc();
  struct Text        out = {0};
  const struct Name *n   = read_name(&p);
  char              *name, *body, *list, *value, one[2] = {0};
  const char        *q;
  int                any = 0;

  if (!n) {
    as_error(".irp needs a name");
    free(block(repeats, ".endr", NULL));
    return;
  }
  name = copy(n->chars, n->bytes);
  p    = separator(p);
  list = copy(p, strlen(p));
  body = block(repeats, ".endr", NULL);
  append(&out, "", 0);
  for (q = list; *q; any = 1) {
    if (chars) {
      one[0] = *q++;
      if (one[0] == '"')
        continue;
      value = one;
      substitute(&out, body, &name, &value, 1, -1);
    } else {
      value = argument(&q, 0);
      q     = separator(q);
      substitute(&out, body, &name, &value, 1, -1);
      free(value);
    }
  }
  if (!any) {
    value = one;
    substitute(&out, body, &name, &value, 1, -1);
  }
  free(name);
  free(list);
  free(body);
  source_text(out.s, at.file, at.line + 1);
}

/* the two strings of .ifc and .ifeqs */
static int
same(const char *p)
{
  const char *q;
  char       *a, *b;
  int         eq;

  p = skip_space(p);
  if (*p == '\'' || *p == '"') {
    char quote = *p++;

    q = strchr(p, quote);
    a = copy(p, q ? (size_t)(q - p) : strlen(p));
    p = separator(q ? q + 1 : "");
    if (*p == quote) {
      ++p;
      q = strchr(p, quote);
      b = copy(p, q ? (size_t)(q - p) : strlen(p));
    } else {
      b = copy(p, strlen(p));
    }
  } else {
    q = strchr(p, ',');
    a = copy(p, q ? (size_t)(q - p) : strlen(p));
    for (size_t n = strlen(a); n && (a[n - 1] == ' ' || a[n - 1] == '\t'); --n)
      a[n - 1] = 0;
    p = q ? skip_space(q + 1) : "";
    b = copy(p, strlen(p));
  }
  eq = strcmp(a, b) == 0;
  free(a);
  free(b);
  return eq;
}

static int
test(const char *kind, const char *p)
{
  int64_t n = 0;

  p = skip_space(p);
  if (!strcmp(kind, "def") || !strcmp(kind, "ndef") || !strcmp(kind, "notdef")) {
    const struct Name *name = read_name(&p);
    struct Symbol     *s    = name ? symbol_find(name) : NULL;

    return (s && s->defined) == !strcmp(kind, "def");
  }
  if (!strcmp(kind, "b"))
    return !*p;
  if (!strcmp(kind, "nb"))
    return *p != 0;
  if (!strcmp(kind, "c") || !strcmp(kind, "eqs"))
    return same(p);
  if (!strcmp(kind, "nc") || !strcmp(kind, "nes"))
    return !same(p);
  expr_registers = 1;
  if (!expr_absolute(&p, &n))
    n = 0;
  expr_registers = 0;
  if (!*kind || !strcmp(kind, "ne"))
    return n != 0;
  if (!strcmp(kind, "eq"))
    return n == 0;
  if (!strcmp(kind, "gt"))
    return n > 0;
  if (!strcmp(kind, "ge"))
    return n >= 0;
  if (!strcmp(kind, "lt"))
    return n < 0;
  if (!strcmp(kind, "le"))
    return n <= 0;
  as_error("unknown conditional .if%s", kind);
  return 0;
}

/* 1 if s was a conditional */
static int
conditional(const char *s)
{
  char   word[16];
  size_t n;
  int    skipping = ncond && !conds[ncond - 1].taking;

  if (s[0] != '.')
    return 0;
  for (n = 1; isalpha((unsigned char)s[n]) && n < sizeof(word); ++n)
    word[n - 1] = s[n];
  if (n >= sizeof(word) || is_name_char((unsigned char)s[n]))
    return 0;
  word[n - 1] = 0;
  s += n;
  if (strncmp(word, "if", 2) == 0) {
    struct Cond c = {0};

    if (ncond == COND_MAX) {
      as_error("conditionals nested too deep");
      return 1;
    }
    c.taking       = !skipping && test(word + 2, s);
    c.done         = skipping || c.taking;
    conds[ncond++] = c;
    return 1;
  }
  if (strcmp(word, "else") && strcmp(word, "elseif") && strcmp(word, "endif"))
    return 0;
  if (!ncond) {
    as_error(".%s without .if", word);
    return 1;
  }
  if (word[1] == 'n') {
    --ncond;
  } else {
    struct Cond *c = &conds[ncond - 1];

    c->taking = !c->done && (!word[4] || test("", s));
    c->done |= c->taking;
  }
  return 1;
}

/* "x = %eax", or "y = x" of such a name, makes a name for a register */
int
symbol_alias(struct Symbol *sym, const char *p)
{
  const struct Name *other;
  struct Symbol     *s;
  const char        *q = skip_space(p);
  char              *text;
  size_t             n;

  if (*q == '%') {
    for (n = 1; isalnum((unsigned char)q[n]) || q[n] == '(' || q[n] == ')'; ++n)
      ;
    if (*skip_space(q + n))
      return 0;
    if (!(text = malloc(n + 1))) {
      as_error("out of memory");
      return 1;
    }
    memcpy(text, q, n);
    text[n] = 0;
  } else {
    if (!(other = read_name(&q)) || *skip_space(q) || !(s = symbol_find(other)) || !s->reg)
      return 0;
    text = (char *)s->reg;
  }
  sym->reg = text;
  return 1;
}

static void
assign(const struct Name *name, const char *p)
{
  struct Expr *e;

  if (symbol_alias(symbol_get(name), p))
    return;
  e = expr_read(&p);

  if (!e)
    return;
  if (*skip_space(p))
    as_error("text after the value of %.*s", NAMES(name));
  if (name->bytes == 1 && name->chars[0] == '.') {
    struct Frag *f = frag_new(FRAG_ORG);

    f->expr = e;
    return;
  }
  symbol_set(symbol_get(name), e);
}

void
statement(char *text)
{
  const char        *p = skip_space(text), *q;
  const struct Name *name;
  struct Macro      *m;

  if (ncond && !conds[ncond - 1].taking) {
    conditional(p);
    return;
  }
  for (;;) {
    q = p;
    if (*q >= '0' && *q <= '9') {
      char *end;
      long  number = strtol(q, &end, 10);

      end = (char *)skip_space(end);
      if (*end != ':')
        break;
      symbol_label(symbol_numbered(number, NUMBERED_DEFINE));
      p = skip_space(end + 1);
      continue;
    }
    if (!(name = read_name(&q)))
      break;
    q = skip_space(q);
    if (*q == ':') {
      symbol_label(symbol_get(name));
      p = skip_space(q + 1);
      continue;
    }
    if (*q == '=' && q[1] != '=') {
      assign(name, q + 1);
      return;
    }
    break;
  }
  if (!*p || conditional(p))
    return;

  q    = p;
  name = read_name(&q);
  if (name && macros.entries && (m = table_get(&macros, name))) {
    call(m, q);
    return;
  }
  if (*p != '.') {
    instruction(p);
    return;
  }
  q = skip_space(q);
  if (word_is(p, ".macro")) {
    define(q);
  } else if (word_is(p, ".rept")) {
    repeat(q);
  } else if (word_is(p, ".irp") || word_is(p, ".irpc")) {
    iterate(q, p[4] == 'c');
  } else if (word_is(p, ".exitm")) {
    source_exit();
    ncond = 0;
  } else if (word_is(p, ".purgem")) {
    const struct Name *n = read_name(&q);

    if (!n || !macros.entries || !table_delete(&macros, n))
      as_error("no such macro to purge");
  } else if (word_is(p, ".endm") || word_is(p, ".endr")) {
    as_error("%s closes nothing", p);
  } else if (name) {
    directive(name, q);
  } else {
    as_error("directive expected");
  }
}

/* called when the source ends */
void
conditionals_end(void)
{
  if (ncond)
    as_error(".if without .endif");
}
