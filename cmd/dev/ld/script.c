/* parses linker scripts. the layout used without -T is one too */

#include "script.h"

#include <ctype.h>
#include <string.h>
#include "noreturn.h"

struct Script script = {.tail = &script.stmts};

struct Lexer {
  const char *name, *p;
  int         line;
  int         quoted; /* the last token was a string */
};

static const char default_script[] =
    "SECTIONS\n"
    "{\n"
    "  . = SEGMENT_START(\"text-segment\", IMAGE_BASE) + SIZEOF_HEADERS;\n"
    "  .interp : { *(.interp) }\n"
    "  .note.gnu.build-id : { *(.note.gnu.build-id) }\n"
    "  .note.gnu.property : { *(.note.gnu.property) }\n"
    "  .note.ABI-tag : { *(.note.ABI-tag) }\n"
    "  .rela.dyn : { *(.rela.dyn) }\n"
    "  .rel.dyn : { *(.rel.dyn) }\n"
    "  .rela.iplt : {\n"
    "    PROVIDE_HIDDEN(__rela_iplt_start = .);\n"
    "    PROVIDE_HIDDEN(__rel_iplt_start = .);\n"
    "    *(.rela.iplt)\n"
    "    PROVIDE_HIDDEN(__rela_iplt_end = .);\n"
    "    PROVIDE_HIDDEN(__rel_iplt_end = .);\n"
    "  }\n"
    "  . = ALIGN(CONSTANT(MAXPAGESIZE));\n"
    "  .init : { KEEP(*(.init)) }\n"
    "  .iplt : { *(.iplt) }\n"
    "  .plt : { *(.plt) }\n"
    "  .text : {\n"
    "    *(.text.unlikely .text.unlikely.*)\n"
    "    *(.text.hot .text.hot.*)\n"
    "    *(.text .text.* .gnu.linkonce.t.*)\n"
    "  }\n"
    "  .fini : { KEEP(*(.fini)) }\n"
    "  PROVIDE(__etext = .);\n"
    "  PROVIDE(_etext = .);\n"
    "  PROVIDE(etext = .);\n"
    "  . = ALIGN(CONSTANT(MAXPAGESIZE));\n"
    "  .rodata : { *(.rodata .rodata.* .gnu.linkonce.r.*) }\n"
    "  .eh_frame : { KEEP(*(.eh_frame)) }\n"
    "  .gcc_except_table : { *(.gcc_except_table .gcc_except_table.*) }\n"
    "  . = ALIGN(CONSTANT(MAXPAGESIZE));\n"
    "  .tdata : { *(.tdata .tdata.* .gnu.linkonce.td.*) }\n"
    "  .tbss : { *(.tbss .tbss.* .gnu.linkonce.tb.*) *(.tcommon) }\n"
    "  .preinit_array : {\n"
    "    PROVIDE_HIDDEN(__preinit_array_start = .);\n"
    "    KEEP(*(.preinit_array))\n"
    "    PROVIDE_HIDDEN(__preinit_array_end = .);\n"
    "  }\n"
    "  .init_array : {\n"
    "    PROVIDE_HIDDEN(__init_array_start = .);\n"
    "    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))\n"
    "    KEEP(*(.init_array EXCLUDE_FILE(*crtbegin*.o *crtend*.o) .ctors))\n"
    "    PROVIDE_HIDDEN(__init_array_end = .);\n"
    "  }\n"
    "  .fini_array : {\n"
    "    PROVIDE_HIDDEN(__fini_array_start = .);\n"
    "    KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))\n"
    "    KEEP(*(.fini_array EXCLUDE_FILE(*crtbegin*.o *crtend*.o) .dtors))\n"
    "    PROVIDE_HIDDEN(__fini_array_end = .);\n"
    "  }\n"
    "  .ctors : { KEEP(*(.ctors)) }\n"
    "  .dtors : { KEEP(*(.dtors)) }\n"
    "  .data.rel.ro : { *(.data.rel.ro .data.rel.ro.*) }\n"
    "  .got : { *(.got) *(.igot.plt) *(.got.plt) }\n"
    "  .data : { *(.data .data.* .gnu.linkonce.d.*) }\n"
    "  _edata = .;\n"
    "  PROVIDE(edata = .);\n"
    "  __bss_start = .;\n"
    "  __bss_start__ = .;\n"
    "  .bss : {\n"
    "    *(.dynbss)\n"
    "    *(.bss .bss.* .gnu.linkonce.b.*)\n"
    "    *(COMMON)\n"
    "    . = ALIGN(. != 0 ? 8 : 1);\n"
    "  }\n"
    "  _bss_end__ = .;\n"
    "  __bss_end__ = .;\n"
    "  __end__ = .;\n"
    "  _end = .;\n"
    "  PROVIDE(end = .);\n"
    "  /DISCARD/ : { *(.note.GNU-stack) *(.gnu_debuglink) *(.gnu.lto_*) }\n"
    "}\n";

const char *
script_default(void)
{
  return default_script;
}

struct Stmt *
stmt_new(int kind)
{
  struct Stmt *s = ecalloc(1, sizeof(*s));

  s->kind = kind;
  return s;
}

struct OutSec *
outsec_new(const char *name)
{
  struct OutSec *o = ecalloc(1, sizeof(*o));

  o->name = name;
  o->tail = &o->body;
  return o;
}

struct Region *
region_find(const char *name)
{
  for (size_t i = 0; i < script.nregion; ++i)
    if (!strcmp(script.region[i].name, name))
      return &script.region[i];
  return NULL;
}

static noreturn void
bad(const struct Lexer *lx, const char *what, const char *token)
{
  fatal("%s:%d: %s%s%s", lx->name, lx->line, what, token ? ": " : "", token ? token : "");
}

static void
blanks(struct Lexer *lx)
{
  for (;;) {
    if (*lx->p == '\n') {
      ++lx->line;
      ++lx->p;
    } else if (isspace((unsigned char)*lx->p)) {
      ++lx->p;
    } else if (lx->p[0] == '/' && lx->p[1] == '*') {
      const char *end = strstr(lx->p + 2, "*/");

      if (!end)
        bad(lx, "a comment is not closed", NULL);
      for (; lx->p < end + 2; ++lx->p)
        lx->line += *lx->p == '\n';
    } else if (*lx->p == '#') {
      lx->p += strcspn(lx->p, "\n");
    } else {
      return;
    }
  }
}

/* operators, longest first */
static const char *const operators[] = {
    "<<=",
    ">>=",
    "==",
    "!=",
    "<=",
    ">=",
    "&&",
    "||",
    "<<",
    ">>",
    "+=",
    "-=",
    "*=",
    "/=",
    "&=",
    "|=",
};

static size_t
operator_at(const char *p)
{
  for (size_t i = 0; i < sizeof(operators) / sizeof(operators[0]); ++i)
    if (!strncmp(p, operators[i], strlen(operators[i])))
      return strlen(operators[i]);
  return 0;
}

static int
is_assign(const char *t)
{
  static const char *const all[] = {"=", "+=", "-=", "*=", "/=", "&=", "|=", "<<=", ">>="};

  for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i)
    if (!strcmp(t, all[i]))
      return 1;
  return 0;
}

/* the next token, "" at the end. names and patterns are read whole when wild,
 * and split at operators in expressions */
static const char *
next(struct Lexer *lx, int wild)
{
  const char *p;
  size_t      n = 0;

  blanks(lx);
  p          = lx->p;
  lx->quoted = 0;
  if (!*p)
    return "";
  if (*p == '"') {
    const char *end = strchr(p + 1, '"');

    if (!end)
      bad(lx, "a string is not closed", NULL);
    lx->p      = end + 1;
    lx->quoted = 1;
    return estrndup(p + 1, end - p - 1);
  }
  if (wild) {
    if (strchr("(){};:,>", *p)) {
      n = 1;
    } else if (*p == '='
               || (strchr("+-*/&|<", *p) && operator_at(p) && p[operator_at(p) - 1] == '=')) {
      n = *p == '=' ? 1 : operator_at(p);
    } else {
      while (p[n] && !isspace((unsigned char)p[n]) && !strchr("(){};:,=>\"", p[n])
             && !(p[n] == '/' && p[n + 1] == '*') && !(strchr("+-&|<", p[n]) && p[n + 1] == '='))
        ++n;
    }
  } else if (isalpha((unsigned char)*p) || *p == '_' || *p == '.' || *p == '$') {
    while (isalnum((unsigned char)p[n]) || p[n] == '_' || p[n] == '.' || p[n] == '$')
      ++n;
  } else if (isdigit((unsigned char)*p)) {
    while (isalnum((unsigned char)p[n]))
      ++n;
  } else {
    n = operator_at(p);
    if (!n)
      n = 1;
  }
  lx->p = p + n;
  return estrndup(p, n);
}

static const char *
peek(struct Lexer *lx, int wild)
{
  struct Lexer saved = *lx;
  const char  *t     = next(lx, wild);

  *lx = saved;
  return t;
}

static int
accept(struct Lexer *lx, const char *t)
{
  struct Lexer saved = *lx;

  if (!strcmp(next(lx, 0), t))
    return 1;
  *lx = saved;
  return 0;
}

static void
expect(struct Lexer *lx, const char *t)
{
  const char *got = next(lx, 0);

  if (strcmp(got, t)) {
    char *what = emalloc(strlen(t) + 16);

    sprintf(what, "expected %s", t);
    bad(lx, what, got);
  }
}

static struct Expr *expression(struct Lexer *);

static struct Expr *
node(int op, struct Expr *a, struct Expr *b)
{
  struct Expr *e = ecalloc(1, sizeof(*e));

  e->op = op;
  e->a  = a;
  e->b  = b;
  return e;
}

static struct Expr *
number(uint64_t v)
{
  struct Expr *e = node(E_NUM, NULL, NULL);

  e->num = v;
  return e;
}

static uint64_t
parse_number(struct Lexer *lx, const char *t)
{
  char    *end;
  uint64_t v;
  size_t   n = strlen(t);

  if (n > 1 && (t[n - 1] == 'h' || t[n - 1] == 'H'))
    v = strtoull(t, &end, 16), end += *end == 'h' || *end == 'H';
  else
    v = strtoull(t, &end, 0);
  if (*end == 'K' || *end == 'k')
    v <<= 10, ++end;
  else if (*end == 'M' || *end == 'm')
    v <<= 20, ++end;
  if (*end)
    bad(lx, "bad number", t);
  return v;
}

static struct Expr *
primary(struct Lexer *lx)
{
  static const struct {
    const char *name;
    int         op, args; /* -1 a name, -2 a string and an expression */
  } functions[] = {
      {"ABSOLUTE", E_ABSOLUTE, 1},
      {"ADDR", E_ADDR, -1},
      {"ALIGN", E_ALIGN_DOT, 1},
      {"ALIGNOF", E_ALIGNOF, -1},
      {"BLOCK", E_ALIGN_DOT, 1},
      {"DATA_SEGMENT_ALIGN", E_DATA_ALIGN, 2},
      {"DATA_SEGMENT_END", E_ABSOLUTE, 1},
      {"DATA_SEGMENT_RELRO_END", E_ABSOLUTE, 2},
      {"DEFINED", E_DEFINED, -1},
      {"LENGTH", E_LENGTH, -1},
      {"LOADADDR", E_LOADADDR, -1},
      {"LOG2CEIL", E_LOG2CEIL, 1},
      {"MAX", E_MAX, 2},
      {"MIN", E_MIN, 2},
      {"ORIGIN", E_ORIGIN, -1},
      {"SEGMENT_START", E_SEGMENT_START, -2},
      {"SIZEOF", E_SIZEOF, -1},
  };
  const char  *t = next(lx, 0);
  struct Expr *e;

  if (lx->quoted) {
    e       = node(E_SYM, NULL, NULL);
    e->name = t;
    return e;
  }
  if (!strcmp(t, "(")) {
    e = expression(lx);
    expect(lx, ")");
    return e;
  }
  if (!strcmp(t, "-"))
    return node(E_NEG, primary(lx), NULL);
  if (!strcmp(t, "!"))
    return node(E_NOT, primary(lx), NULL);
  if (!strcmp(t, "~"))
    return node(E_COMPL, primary(lx), NULL);
  if (!strcmp(t, "+"))
    return primary(lx);
  if (isdigit((unsigned char)*t))
    return number(parse_number(lx, t));
  if (!strcmp(t, "."))
    return node(E_DOT, NULL, NULL);
  if (!strcmp(t, "SIZEOF_HEADERS"))
    return node(E_HEADERS, NULL, NULL);
  if (!strcmp(t, "IMAGE_BASE"))
    return number(opt.image_base);
  if (!strcmp(t, "CONSTANT")) {
    const char *which;

    expect(lx, "(");
    which = next(lx, 0);
    expect(lx, ")");
    if (!strcmp(which, "MAXPAGESIZE"))
      return node(E_MAXPAGE, NULL, NULL);
    if (!strcmp(which, "COMMONPAGESIZE"))
      return node(E_COMMONPAGE, NULL, NULL);
    bad(lx, "unknown constant", which);
  }
  if (!strcmp(t, "ASSERT")) {
    /* as an expression it stands for where dot is */
    expect(lx, "(");
    expression(lx);
    expect(lx, ",");
    next(lx, 1);
    expect(lx, ")");
    return node(E_DOT, NULL, NULL);
  }
  if (!(isalpha((unsigned char)*t) || *t == '_' || *t == '.' || *t == '$'))
    bad(lx, "expected a value", t);
  if (accept(lx, "(")) {
    for (size_t i = 0; i < sizeof(functions) / sizeof(functions[0]); ++i) {
      if (strcmp(functions[i].name, t))
        continue;
      e = node(functions[i].op, NULL, NULL);
      if (functions[i].args == -1) {
        e->name = next(lx, 1);
      } else if (functions[i].args == -2) {
        e->name = next(lx, 1);
        expect(lx, ",");
        e->a = expression(lx);
      } else {
        e->a = expression(lx);
        if (accept(lx, ",")) {
          e->b = expression(lx);
          if (e->op == E_ALIGN_DOT)
            e->op = E_ALIGN;
        }
      }
      expect(lx, ")");
      return e;
    }
    bad(lx, "unknown function", t);
  }
  e       = node(E_SYM, NULL, NULL);
  e->name = t;
  return e;
}

static struct Expr *
binary(struct Lexer *lx, int level)
{
  static const struct {
    const char *text;
    int         op, level;
  } ops[] = {
      {"||", E_LOR, 1},
      {"&&", E_LAND, 2},
      {"|", E_OR, 3},
      {"^", E_XOR, 4},
      {"&", E_AND, 5},
      {"==", E_EQ, 6},
      {"!=", E_NE, 6},
      {"<", E_LT, 7},
      {">", E_GT, 7},
      {"<=", E_LE, 7},
      {">=", E_GE, 7},
      {"<<", E_SHL, 8},
      {">>", E_SHR, 8},
      {"+", E_ADD, 9},
      {"-", E_SUB, 9},
      {"*", E_MUL, 10},
      {"/", E_DIV, 10},
      {"%", E_MOD, 10},
  };
  struct Expr *e = primary(lx);

  for (;;) {
    struct Lexer saved = *lx;
    const char  *t     = next(lx, 0);
    size_t       i;

    for (i = 0; i < sizeof(ops) / sizeof(ops[0]); ++i)
      if (!strcmp(t, ops[i].text) && ops[i].level >= level)
        break;
    if (i == sizeof(ops) / sizeof(ops[0])) {
      *lx = saved;
      return e;
    }
    e = node(ops[i].op, e, binary(lx, ops[i].level + 1));
  }
}

static struct Expr *
expression(struct Lexer *lx)
{
  struct Expr *e = binary(lx, 1);

  if (accept(lx, "?")) {
    struct Expr *c = node(E_COND, e, NULL);

    c->b = expression(lx);
    expect(lx, ":");
    c->c = expression(lx);
    return c;
  }
  return e;
}

static const char *
where(const struct Lexer *lx)
{
  char *s = emalloc(strlen(lx->name) + 16);

  sprintf(s, "%s:%d", lx->name, lx->line);
  return s;
}

/* the statements that may stand anywhere: assignments, PROVIDE and ASSERT.
 * word has been read. NULL if it starts none of them */
static struct Stmt *
common(struct Lexer *lx, const char *word)
{
  struct Stmt *s;
  const char  *op;
  int          provide = 0, hidden = 0;

  if (!strcmp(word, "ASSERT") && accept(lx, "(")) {
    s        = stmt_new(ST_ASSERT);
    s->where = where(lx);
    s->expr  = expression(lx);
    expect(lx, ",");
    s->name = next(lx, 1);
    expect(lx, ")");
    accept(lx, ";");
    return s;
  }
  if (!strcmp(word, "PROVIDE"))
    provide = 1;
  else if (!strcmp(word, "PROVIDE_HIDDEN"))
    provide = hidden = 1;
  else if (!strcmp(word, "HIDDEN"))
    hidden = 1;
  if (provide || hidden) {
    expect(lx, "(");
    word = next(lx, 1);
    op   = next(lx, 1);
    if (!is_assign(op))
      bad(lx, "expected an assignment", op);
  } else {
    struct Lexer saved = *lx;

    op = next(lx, 1);
    if (!is_assign(op)) {
      *lx = saved;
      return NULL;
    }
  }
  s          = stmt_new(ST_ASSIGN);
  s->where   = where(lx);
  s->name    = word;
  s->provide = provide;
  s->hidden  = hidden;
  s->expr    = expression(lx);
  if (strcmp(op, "=")) {
    static const struct {
      const char *text;
      int         op;
    } compound[] = {
        {"+=", E_ADD},
        {"-=", E_SUB},
        {"*=", E_MUL},
        {"/=", E_DIV},
        {"&=", E_AND},
        {"|=", E_OR},
        {"<<=", E_SHL},
        {">>=", E_SHR},
    };
    struct Expr *old = node(!strcmp(word, ".") ? E_DOT : E_SYM, NULL, NULL);

    old->name = word;
    for (size_t i = 0; i < sizeof(compound) / sizeof(compound[0]); ++i)
      if (!strcmp(op, compound[i].text))
        s->expr = node(compound[i].op, old, s->expr);
  }
  if (provide || hidden)
    expect(lx, ")");
  if (!accept(lx, ";"))
    accept(lx, ",");
  return s;
}

static void
push(struct Names *n, const char *s)
{
  n->v         = ereallocarray(n->v, n->n + 1, sizeof(*n->v));
  n->v[n->n++] = s;
}

static void
excluded(struct Lexer *lx, struct Names *n)
{
  expect(lx, "(");
  while (!accept(lx, ")")) {
    const char *t = next(lx, 1);

    if (!*t)
      bad(lx, "EXCLUDE_FILE is not closed", NULL);
    push(n, t);
  }
}

static int
sort_word(const char *w)
{
  if (!strcmp(w, "SORT") || !strcmp(w, "SORT_BY_NAME"))
    return SORT_NAME;
  if (!strcmp(w, "SORT_BY_ALIGNMENT"))
    return SORT_ALIGNMENT;
  if (!strcmp(w, "SORT_BY_INIT_PRIORITY"))
    return SORT_PRIORITY;
  return SORT_NONE;
}

/* the section patterns between the parentheses of an input description */
static void
patterns(struct Lexer *lx, struct Stmt *s, int sort, struct Names exclude)
{
  for (;;) {
    const char *w = next(lx, 1);
    int         by;

    if (!strcmp(w, ")"))
      return;
    if (!*w)
      bad(lx, "an input description is not closed", NULL);
    if (!strcmp(w, ","))
      continue;
    if (!strcmp(w, "EXCLUDE_FILE")) {
      excluded(lx, &exclude);
      continue;
    }
    if (((by = sort_word(w)) || !strcmp(w, "SORT_NONE")) && accept(lx, "(")) {
      patterns(lx, s, by ? by : sort, exclude);
      continue;
    }
    s->wanted               = ereallocarray(s->wanted, s->nwanted + 1, sizeof(*s->wanted));
    s->wanted[s->nwanted++] = (struct Wanted){.pattern = w, .exclude = exclude, .sort = sort};
    exclude                 = (struct Names){0};
  }
}

/* file(patterns), with its word read */
static struct Stmt *
input(struct Lexer *lx, const char *w, int keep)
{
  struct Stmt *s    = stmt_new(ST_INPUT);
  struct Names none = {0};
  int          sort;

  s->where = where(lx);
  s->keep  = keep;
  while (!strcmp(w, "EXCLUDE_FILE")) {
    excluded(lx, &s->exclude_file);
    w = next(lx, 1);
  }
  if ((sort = sort_word(w)) && accept(lx, "(")) {
    s->sort_file = sort;
    w            = next(lx, 1);
    s->file      = w;
    expect(lx, ")");
  } else {
    s->file = w;
  }
  if (accept(lx, "(")) {
    patterns(lx, s, SORT_NONE, none);
  } else {
    /* a bare file name is all of its sections */
    s->wanted          = ecalloc(1, sizeof(*s->wanted));
    s->wanted->pattern = "*";
    s->nwanted         = 1;
  }
  return s;
}

static void
append(struct OutSec *o, struct Stmt *s)
{
  *o->tail = s;
  o->tail  = &s->next;
}

static void
output_body(struct Lexer *lx, struct OutSec *o)
{
  for (;;) {
    const char  *w = next(lx, 1);
    struct Stmt *s;

    if (!strcmp(w, "}"))
      return;
    if (!*w)
      bad(lx, "an output section is not closed", o->name);
    if (!strcmp(w, ";") || !strcmp(w, "CONSTRUCTORS") || !strcmp(w, "CREATE_OBJECT_SYMBOLS"))
      continue;
    if ((s = common(lx, w))) {
      append(o, s);
      continue;
    }
    if ((!strcmp(w, "BYTE") || !strcmp(w, "SHORT") || !strcmp(w, "LONG") || !strcmp(w, "QUAD")
         || !strcmp(w, "SQUAD"))
        && accept(lx, "(")) {
      s        = stmt_new(ST_DATA);
      s->where = where(lx);
      s->width = *w == 'B' ? 1 : !strcmp(w, "SHORT") ? 2 : *w == 'L' ? 4 : 8;
      s->expr  = expression(lx);
      expect(lx, ")");
    } else if (!strcmp(w, "FILL") && accept(lx, "(")) {
      s       = stmt_new(ST_FILL);
      s->expr = expression(lx);
      expect(lx, ")");
    } else if (!strcmp(w, "KEEP") && accept(lx, "(")) {
      s = input(lx, next(lx, 1), 1);
      expect(lx, ")");
    } else {
      s = input(lx, w, 0);
    }
    append(o, s);
  }
}

/* what may follow the body: >region, AT>region, :phdr and =fill */
static void
output_tail(struct Lexer *lx, struct OutSec *o)
{
  for (;;) {
    if (accept(lx, ">")) {
      o->region = next(lx, 1);
    } else if (!strcmp(peek(lx, 1), "AT")) {
      next(lx, 1);
      expect(lx, ">");
      o->lma_region = next(lx, 1);
    } else if (accept(lx, ":")) {
      if (o->nphdr == MAX_PHDR_NAMES)
        bad(lx, "too many program headers for one section", o->name);
      o->phdr[o->nphdr++] = next(lx, 1);
    } else if (accept(lx, "=")) {
      struct Expr *e = expression(lx);

      if (e->op != E_NUM)
        bad(lx, "a fill must be a number", o->name);
      o->fill     = e->num;
      o->has_fill = 1;
    } else {
      accept(lx, ",");
      return;
    }
  }
}

static struct OutSec *
output(struct Lexer *lx, const char *name)
{
  struct OutSec *o     = outsec_new(name);
  struct Lexer   saved = *lx;
  const char    *t     = next(lx, 0);

  /* name [address] [(type)] : */
  if (strcmp(t, ":")) {
    int typed = !strcmp(t, "(");

    if (typed) {
      t     = next(lx, 0);
      typed = !strcmp(t, "NOLOAD") || !strcmp(t, "DSECT") || !strcmp(t, "COPY")
              || !strcmp(t, "INFO") || !strcmp(t, "OVERLAY");
    }
    *lx = saved;
    if (!typed)
      o->addr = expression(lx);
    if (accept(lx, "(")) {
      o->noload = !strcmp(next(lx, 0), "NOLOAD");
      expect(lx, ")");
    }
    expect(lx, ":");
  }
  while (!accept(lx, "{")) {
    t = next(lx, 0);
    if (!strcmp(t, "ONLY_IF_RO")) {
      o->only_if = 1;
    } else if (!strcmp(t, "ONLY_IF_RW")) {
      o->only_if = 2;
    } else if (!strcmp(t, "ALIGN_WITH_INPUT") || !strcmp(t, "SPECIAL")) {
      continue;
    } else {
      struct Expr **to = !strcmp(t, "AT")         ? &o->at
                         : !strcmp(t, "ALIGN")    ? &o->align
                         : !strcmp(t, "SUBALIGN") ? &o->subalign
                                                  : NULL;

      if (!to)
        bad(lx, "expected the body of a section", t);
      expect(lx, "(");
      *to = expression(lx);
      expect(lx, ")");
    }
  }
  output_body(lx, o);
  output_tail(lx, o);
  return o;
}

static void
add(struct Stmt *s)
{
  *script.tail = s;
  script.tail  = &s->next;
}

static void
sections(struct Lexer *lx)
{
  script.has_sections = 1;
  expect(lx, "{");
  for (;;) {
    const char  *w = next(lx, 1);
    struct Stmt *s;

    if (!strcmp(w, "}"))
      return;
    if (!*w)
      bad(lx, "SECTIONS is not closed", NULL);
    if (!strcmp(w, ";"))
      continue;
    if (!strcmp(w, "ENTRY") && accept(lx, "(")) {
      const char *entry = next(lx, 1);

      if (!opt.entry)
        opt.entry = entry;
      expect(lx, ")");
      continue;
    }
    if (!(s = common(lx, w))) {
      s      = stmt_new(ST_OUTPUT);
      s->out = output(lx, w);
    }
    add(s);
  }
}

static void
program_headers(struct Lexer *lx)
{
  static const struct {
    const char *name;
    uint32_t    type;
  } types[] = {
      {"PT_NULL", 0},
      {"PT_LOAD", PT_LOAD},
      {"PT_DYNAMIC", PT_DYNAMIC},
      {"PT_INTERP", PT_INTERP},
      {"PT_NOTE", PT_NOTE},
      {"PT_PHDR", PT_PHDR},
      {"PT_TLS", PT_TLS},
      {"PT_GNU_STACK", PT_GNU_STACK},
      {"PT_GNU_RELRO", PT_GNU_RELRO},
  };

  expect(lx, "{");
  while (!accept(lx, "}")) {
    struct PhdrSpec p = {.name = next(lx, 1)};
    const char     *t = next(lx, 0);
    size_t          i;

    for (i = 0; i < sizeof(types) / sizeof(types[0]) && strcmp(t, types[i].name); ++i)
      ;
    if (i < sizeof(types) / sizeof(types[0]))
      p.type = types[i].type;
    else if (isdigit((unsigned char)*t))
      p.type = parse_number(lx, t);
    else
      bad(lx, "unknown program header type", t);
    while (!accept(lx, ";")) {
      t = next(lx, 0);
      if (!strcmp(t, "FILEHDR")) {
        p.filehdr = 1;
      } else if (!strcmp(t, "PHDRS")) {
        p.phdrs = 1;
      } else if (!strcmp(t, "FLAGS") || !strcmp(t, "AT")) {
        expect(lx, "(");
        *(*t == 'F' ? &p.flags : &p.at) = expression(lx);
        expect(lx, ")");
      } else {
        bad(lx, "unknown word in PHDRS", t);
      }
    }
    script.phdr                 = ereallocarray(script.phdr, script.nphdr + 1, sizeof(p));
    script.phdr[script.nphdr++] = p;
  }
}

static void
memory(struct Lexer *lx)
{
  expect(lx, "{");
  while (!accept(lx, "}")) {
    struct Region r = {.name = next(lx, 1)};
    const char   *t;

    if (accept(lx, "(")) {
      while (*(t = next(lx, 1)) && strcmp(t, ")"))
        ;
    }
    expect(lx, ":");
    for (int i = 0; i < 2; ++i) {
      t = next(lx, 0);
      expect(lx, "=");
      if (*t == 'O' || *t == 'o')
        r.origin = expression(lx);
      else if (*t == 'L' || *t == 'l')
        r.length = expression(lx);
      else
        bad(lx, "expected ORIGIN or LENGTH", t);
      accept(lx, ",");
    }
    script.region                   = ereallocarray(script.region, script.nregion + 1, sizeof(r));
    script.region[script.nregion++] = r;
  }
}

static void
add_name(struct Names *n, const char *name)
{
  n->v         = ereallocarray(n->v, n->n + 1, sizeof(*n->v));
  n->v[n->n++] = name;
}

/* a name or pattern of a version or of a dynamic list */
static const char *
member(struct Lexer *lx)
{
  const char *w = next(lx, 1);

  if (!*w)
    bad(lx, "a list of names is not closed", NULL);
  if (!strcmp(w, "extern"))
    bad(lx, "names of another language are not matched", NULL);
  return w;
}

/* one node of a version script, its name already read unless it has none */
static void
version(struct Lexer *lx, const char *name)
{
  struct Version v    = {.name = name};
  struct Names  *into = &v.global;
  const char    *w;

  if (name)
    expect(lx, "{");
  while (!accept(lx, "}")) {
    w = member(lx);
    if ((!strcmp(w, "global") || !strcmp(w, "local")) && accept(lx, ":")) {
      into = *w == 'g' ? &v.global : &v.local;
      continue;
    }
    add_name(into, w);
    accept(lx, ";");
  }
  if (!accept(lx, ";")) {
    v.parent = next(lx, 1);
    expect(lx, ";");
  }
  script.version                    = ereallocarray(script.version, script.nversion + 1, sizeof(v));
  script.version[script.nversion++] = v;
}

static void
versions(struct Lexer *lx, const char *end)
{
  const char *w;

  while (strcmp(w = next(lx, 1), end)) {
    if (!*w)
      bad(lx, "VERSION is not closed", NULL);
    version(lx, strcmp(w, "{") ? w : NULL);
  }
}

void
script_versions(const char *name, const char *text)
{
  struct Lexer lx = {.name = name, .p = text, .line = 1};

  versions(&lx, "");
}

void
script_dynamic_list(const char *name, const char *text)
{
  struct Lexer lx = {.name = name, .p = text, .line = 1};

  while (!accept(&lx, "")) {
    expect(&lx, "{");
    while (!accept(&lx, "}")) {
      add_name(&script.dynamic, member(&lx));
      accept(&lx, ";");
    }
    accept(&lx, ";");
  }
}

static void
skip_group(struct Lexer *lx, const char *open, const char *close)
{
  int depth = 1;

  expect(lx, open);
  while (depth) {
    const char *t = next(lx, 1);

    if (!*t)
      bad(lx, "expected", close);
    depth += !strcmp(t, open);
    depth -= !strcmp(t, close);
  }
}

/* INPUT and GROUP, whose files are read as they are named */
static void
inputs(struct Lexer *lx)
{
  expect(lx, "(");
  for (;;) {
    const char *t = next(lx, 1);

    if (!strcmp(t, ")"))
      return;
    if (!*t)
      bad(lx, "INPUT is not closed", NULL);
    if (!strcmp(t, ","))
      continue;
    if (!strcmp(t, "AS_NEEDED"))
      inputs(lx);
    else if (!lx->quoted && !strncmp(t, "-l", 2))
      input_library(t + 2);
    else
      input_file(t, 1);
  }
}

struct Script *
script_parse(const char *name, const char *text)
{
  struct Lexer lx = {.name = name, .p = text, .line = 1};

  for (;;) {
    const char  *w = next(&lx, 1);
    struct Stmt *s;

    if (!*w)
      return &script;
    if (!strcmp(w, ";"))
      continue;
    if (!strcmp(w, "SECTIONS")) {
      sections(&lx);
    } else if (!strcmp(w, "PHDRS")) {
      program_headers(&lx);
    } else if (!strcmp(w, "MEMORY")) {
      memory(&lx);
    } else if (!strcmp(w, "INPUT") || !strcmp(w, "GROUP")) {
      inputs(&lx);
    } else if (!strcmp(w, "ENTRY")) {
      expect(&lx, "(");
      w = next(&lx, 1);
      if (!opt.entry)
        opt.entry = w;
      expect(&lx, ")");
    } else if (!strcmp(w, "OUTPUT")) {
      expect(&lx, "(");
      w = next(&lx, 1);
      if (!opt.output)
        opt.output = w;
      expect(&lx, ")");
    } else if (!strcmp(w, "SEARCH_DIR")) {
      expect(&lx, "(");
      opt.libdir                = ereallocarray(opt.libdir, opt.nlibdir + 1, sizeof(*opt.libdir));
      opt.libdir[opt.nlibdir++] = next(&lx, 1);
      expect(&lx, ")");
    } else if (!strcmp(w, "EXTERN")) {
      expect(&lx, "(");
      while (strcmp(w = next(&lx, 1), ")") && *w)
        symbol_require(symbol_get(w), NULL);
    } else if (!strcmp(w, "OUTPUT_FORMAT") || !strcmp(w, "OUTPUT_ARCH") || !strcmp(w, "TARGET")
               || !strcmp(w, "STARTUP")) {
      skip_group(&lx, "(", ")");
    } else if (!strcmp(w, "VERSION")) {
      expect(&lx, "{");
      versions(&lx, "}");
    } else if ((s = common(&lx, w))) {
      add(s);
    } else {
      bad(&lx, "unknown script command", w);
    }
  }
}
