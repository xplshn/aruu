/* carries out the script: which input section goes into which output section,
 * at what address, in which segment and where in the file */

#include "script.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define PASSES 20

struct OutSec *outputs;
struct Segment segment[MAX_SEGMENTS];
size_t         nsegment;

static int      changed, final;
static uint64_t headers_size;

/* where the script first put dot */
static uint64_t first_dot;

/* the lma less the vma of the last section placed */
static uint64_t load_delta;

static uint64_t
align_up(uint64_t v, uint64_t a)
{
  return a > 1 ? (v + a - 1) / a * a : v;
}

int
matches(const char *p, const char *s)
{
  for (; *p; ++p, ++s) {
    if (*p == '*') {
      while (p[1] == '*')
        ++p;
      if (!p[1])
        return 1;
      for (; *s; ++s)
        if (matches(p + 1, s))
          return 1;
      return 0;
    }
    if (!*s)
      return 0;
    if (*p == '[') {
      int negate = p[1] == '!' || p[1] == '^', found = 0;

      for (p += 1 + negate; *p && *p != ']'; ++p) {
        if (p[1] == '-' && p[2] && p[2] != ']') {
          found |= *s >= p[0] && *s <= p[2];
          p += 2;
        } else {
          found |= *s == *p;
        }
      }
      if (!*p || found == negate)
        return 0;
    } else if (*p != '?' && *p != *s) {
      return 0;
    }
  }
  return !*s;
}

static int
file_matches(const char *pattern, const struct Object *o)
{
  const char *colon;

  if (!strcmp(pattern, "*"))
    return 1;
  if (matches(pattern, o->file) || (o->member && matches(pattern, o->member)))
    return 1;
  /* archive:member */
  colon = strchr(pattern, ':');
  if (colon && o->member) {
    char *archive = estrndup(pattern, colon - pattern);
    int   yes =
        (!*archive || matches(archive, o->file)) && (!colon[1] || matches(colon + 1, o->member));

    free(archive);
    return yes;
  }
  return 0;
}

static int
any_matches(const struct Names *n, const struct Object *o)
{
  for (size_t i = 0; i < n->n; ++i)
    if (file_matches(n->v[i], o))
      return 1;
  return 0;
}

struct List {
  struct InSec **v;
  size_t         n, cap;
};

static void
push(struct List *l, struct InSec *s)
{
  if (l->n == l->cap) {
    l->cap = 2 * l->cap + 8;
    l->v   = ereallocarray(l->v, l->cap, sizeof(*l->v));
  }
  l->v[l->n++] = s;
}

static long
priority(const char *name)
{
  const char *dot = strrchr(name, '.');
  char       *end;
  long        v;

  if (!dot || !isdigit((unsigned char)dot[1]))
    return 1 << 20;
  v = strtol(dot + 1, &end, 10);
  if (*end)
    return 1 << 20;
  /* .ctors and .dtors count down */
  return !strncmp(name, ".ctors.", 7) || !strncmp(name, ".dtors.", 7) ? 65535 - v : v;
}

static int sorting;

/* qsort is not stable, so equal ones are told apart by where they were */
struct Sorted {
  struct InSec *s;
  size_t        at;
};

static int
compare(const void *a, const void *b)
{
  const struct Sorted *x = a, *y = b;
  long                 d = 0;

  if (sorting == SORT_NAME)
    d = strcmp(x->s->name, y->s->name);
  else if (sorting == SORT_ALIGNMENT)
    d = x->s->align < y->s->align ? 1 : x->s->align > y->s->align ? -1 : 0;
  else if (sorting == SORT_PRIORITY)
    d = priority(x->s->name) - priority(y->s->name);
  if (!d)
    d = x->at < y->at ? -1 : 1;
  return d < 0 ? -1 : 1;
}

static void
sort(struct InSec **v, size_t n, int how)
{
  struct Sorted *s;

  if (n < 2 || !how)
    return;
  s = ecalloc(n, sizeof(*s));
  for (size_t i = 0; i < n; ++i)
    s[i] = (struct Sorted){v[i], i};
  sorting = how;
  qsort(s, n, sizeof(*s), compare);
  for (size_t i = 0; i < n; ++i)
    v[i] = s[i].s;
  free(s);
}

/* the sections of the linker are a list and those of an object an array */
static struct InSec *
first_section(struct Object *o)
{
  return o->nsec || o == internal ? o->sec : NULL;
}

static struct InSec *
next_section(struct Object *o, struct InSec *s)
{
  if (o == internal)
    return s->group;
  return s + 1 < o->sec + o->nsec ? s + 1 : NULL;
}

#define EACH_SECTION(o, s)                                                                         \
  for (int i_ = 0; i_ < 2; ++i_)                                                                   \
    for (struct Object *o = i_ ? internal : objects; o; o = i_ ? NULL : o->next)                   \
      for (struct InSec *s = first_section(o); s; s = next_section(o, s))

static int
available(const struct InSec *s)
{
  return !s->discarded && !s->out && s->live && (!s->merged || s->merged == s);
}

static void
collect(struct Stmt *st, struct OutSec *out)
{
  struct List list = {0};

  for (size_t k = 0; k < st->nwanted;) {
    size_t from = list.n, end = k + 1;
    int    how = st->wanted[k].sort;

    /* patterns that ask for no order are matched in one pass */
    while (!how && end < st->nwanted && !st->wanted[end].sort)
      ++end;
    EACH_SECTION(o, s)
    {
      if (!available(s) || !file_matches(st->file, o) || any_matches(&st->exclude_file, o))
        continue;
      for (size_t w = k; w < end; ++w)
        if (matches(st->wanted[w].pattern, s->name) && !any_matches(&st->wanted[w].exclude, o)) {
          /* claimed at once, so that no later pattern takes it again */
          s->out = out;
          push(&list, s);
          break;
        }
    }
    sort(list.v + from, list.n - from, how);
    k = end;
  }
  if (st->sort_file)
    sort(list.v, list.n, st->sort_file);
  st->in  = list.v;
  st->nin = list.n;
}

void
layout_keep(void)
{
  for (struct Stmt *st = script.stmts; st; st = st->next) {
    if (st->kind != ST_OUTPUT)
      continue;
    for (struct Stmt *b = st->out->body; b; b = b->next) {
      if (b->kind != ST_INPUT || !b->keep)
        continue;
      EACH_SECTION(o, s)
      {
        if (s->discarded || !file_matches(b->file, o) || any_matches(&b->exclude_file, o))
          continue;
        for (size_t w = 0; w < b->nwanted; ++w)
          if (matches(b->wanted[w].pattern, s->name) && !any_matches(&b->wanted[w].exclude, o))
            s->keep = 1;
      }
    }
  }
}

static int
is_identifier(const char *s)
{
  if (!isalpha((unsigned char)*s) && *s != '_')
    return 0;
  while (isalnum((unsigned char)*s) || *s == '_')
    ++s;
  return !*s;
}

/* where an orphan sorts among the others: code, constants, data, bss, then
 * what is not loaded */
static int
rank(uint64_t flags, uint32_t type)
{
  if (!(flags & SHF_ALLOC))
    return 7;
  if (flags & SHF_EXECINSTR)
    return 1;
  if (!(flags & SHF_WRITE))
    return type == SHT_NOTE ? 0 : 2;
  if (flags & SHF_TLS)
    return type == SHT_NOBITS ? 4 : 3;
  return type == SHT_NOBITS ? 6 : 5;
}

static int
stmt_rank(const struct Stmt *st)
{
  for (struct Stmt *b = st->out->body; b; b = b->next)
    if (b->kind == ST_INPUT && b->nin)
      return rank(b->in[0]->flags, b->in[0]->type);
  return -1;
}

/* a new output statement for s, after the last of its kind */
static struct Stmt *
orphan(struct InSec *s)
{
  struct Stmt  *st = stmt_new(ST_OUTPUT), *in = stmt_new(ST_INPUT);
  struct Stmt **at = NULL;
  int           r = rank(s->flags, s->type), best = -1;

  st->out         = outsec_new(s->name);
  st->out->orphan = 1;
  st->out->body   = in;
  st->out->tail   = &in->next;
  for (struct Stmt **p = &script.stmts; *p; p = &(*p)->next) {
    int k;

    if ((*p)->kind != ST_OUTPUT || (k = stmt_rank(*p)) < 0 || k > r)
      continue;
    if (k >= best) {
      best = k;
      at   = &(*p)->next;
    }
  }
  /* none of its kind or before: in front of what comes after it */
  for (struct Stmt **p = &script.stmts; !at && *p; p = &(*p)->next)
    if ((*p)->kind == ST_OUTPUT && stmt_rank(*p) > r)
      at = p;
  if (!at || opt.relocatable)
    at = script.tail;
  /* stay with the assignments that close the section before */
  while (*at && (*at)->kind == ST_ASSIGN && strcmp((*at)->name, "."))
    at = &(*at)->next;
  st->next = *at;
  *at      = st;
  if (script.tail == at)
    script.tail = &st->next;
  return st;
}

static void
add_to(struct Stmt *in, struct OutSec *out, struct InSec *s)
{
  struct List list = {in->in, in->nin, in->nin};

  push(&list, s);
  in->in  = list.v;
  in->nin = list.n;
  s->out  = out;
}

static void
place_orphans(void)
{
  EACH_SECTION(o, s)
  {
    struct Stmt *home = NULL, *b;

    if (!available(s))
      continue;
    /* sections of a group of a partial link keep to themselves */
    if (!(opt.relocatable && !opt.force_groups && (s->flags & SHF_GROUP)) && s->type != SHT_GROUP)
      for (struct Stmt *st = script.stmts; st && !home; st = st->next)
        if (st->kind == ST_OUTPUT && !strcmp(st->out->name, s->name))
          home = st;
    if (!home)
      home = orphan(s);
    for (b = home->out->body; b && b->next; b = b->next)
      ;
    if (!b || b->kind != ST_INPUT) {
      struct Stmt *in = stmt_new(ST_INPUT);

      *home->out->tail = in;
      home->out->tail  = &in->next;
      b                = in;
    }
    add_to(b, home->out, s);
  }
}

/* what a section is follows from what is in it */
static void
describe(struct OutSec *o)
{
  int inputs = 0, bits = 0, data = 0, first = 1;

  o->type      = SHT_PROGBITS;
  o->alignment = 1;
  for (struct Stmt *b = o->body; b; b = b->next) {
    if (b->kind == ST_DATA)
      data = 1;
    if (b->kind != ST_INPUT)
      continue;
    for (size_t i = 0; i < b->nin; ++i) {
      struct InSec *s     = b->in[i];
      uint64_t      flags = s->flags;

      if (!opt.relocatable)
        flags &= ~(uint64_t)(SHF_GROUP | SHF_EXCLUDE | SHF_GNU_RETAIN);
      else if (opt.force_groups)
        flags &= ~(uint64_t)SHF_GROUP;
      if (!inputs++) {
        o->type    = s->type;
        o->entsize = s->entsize;
      } else if (o->type != s->type) {
        o->type = SHT_PROGBITS;
      }
      if (s->type != SHT_NOBITS)
        bits = 1;
      if (first) {
        o->flags = flags;
        first    = 0;
      } else {
        /* merging holds only while everything in it merges */
        uint64_t merge = o->flags & flags & (SHF_MERGE | SHF_STRINGS);

        o->flags = ((o->flags | flags) & ~(uint64_t)(SHF_MERGE | SHF_STRINGS)) | merge;
        if (o->entsize != s->entsize)
          o->entsize = 0;
      }
      if (s->align > o->alignment)
        o->alignment = s->align;
      if (s->type == SHT_GROUP)
        o->type = SHT_GROUP;
      if (s->flags & SHF_LINK_ORDER)
        o->link_order = s;
    }
  }
  if (data && !bits)
    o->type = SHT_PROGBITS;
  if (inputs && !bits && !data)
    o->type = SHT_NOBITS;
  if (!inputs)
    o->flags = SHF_ALLOC | (data ? SHF_WRITE : 0);
  if (o->noload)
    o->type = SHT_NOBITS;
  o->used     = inputs > 0;
  o->has_data = data;
}

static void
link_outputs(void)
{
  struct OutSec **tail = &outputs;

  for (struct Stmt *st = script.stmts; st; st = st->next)
    if (st->kind == ST_OUTPUT && !st->out->discard) {
      *tail = st->out;
      tail  = &st->out->next;
    }
  *tail = NULL;
}

static void
script_symbol(const char *name, int provide, int hidden)
{
  struct Symbol *s = symbol_find(name);

  if (provide && (!s || !s->ref || (s->kind != SYM_UNDEF && s->kind != SYM_LAZY)))
    return;
  if (!s)
    s = symbol_get(name);
  s->kind    = SYM_DEFINED;
  s->binding = STB_GLOBAL;
  s->script  = 1;
  s->sec     = NULL;
  s->type    = STT_NOTYPE;
  if (hidden)
    s->visibility = STV_HIDDEN;
}

/* marks what an expression names, telling whether any of it is new */
static int
refer(const struct Expr *e)
{
  struct Symbol *s;
  int            found = 0;

  if (!e)
    return 0;
  if (e->op == E_SYM && !(s = symbol_get(e->name))->ref) {
    s->ref = 1;
    found  = 1;
  }
  return refer(e->a) | refer(e->b) | refer(e->c) | found;
}

/* the script asks for names too, a provide only once it is itself asked for */
static int
referred(struct Stmt *st)
{
  struct Symbol *s;
  int            found = 0;

  for (; st; st = st->next) {
    if (st->kind == ST_OUTPUT)
      found |= referred(st->out->body);
    else if (st->kind == ST_ASSIGN && (!st->provide || ((s = symbol_find(st->name)) && s->ref)))
      found |= refer(st->expr);
  }
  return found;
}

static void
declare(struct Stmt *st)
{
  for (; st; st = st->next) {
    if (st->kind == ST_ASSIGN && strcmp(st->name, "."))
      script_symbol(st->name, st->provide, st->hidden);
    if (st->kind == ST_OUTPUT)
      declare(st->out->body);
  }
}

/* names the linker gives meaning to, for those that ask and do not define */
static void
declare_bounds(void)
{
  if (opt.relocatable)
    return;
  script_symbol("__ehdr_start", 1, 1);
  script_symbol("__executable_start", 1, 1);
  script_symbol("_GLOBAL_OFFSET_TABLE_", 1, 1);
  for (struct Symbol *s = symbols; s; s = s->next) {
    const char *name = !strncmp(s->name, "__start_", 8)  ? s->name + 8
                       : !strncmp(s->name, "__stop_", 7) ? s->name + 7
                                                         : NULL;

    if (name && is_identifier(name) && s->ref && (s->kind == SYM_UNDEF || s->kind == SYM_LAZY))
      for (struct OutSec *o = outputs; o; o = o->next)
        if (!strcmp(o->name, name) && o->used) {
          script_symbol(s->name, 0, 1);
          break;
        }
  }
}

void
layout_prepare(void)
{
  for (struct Stmt *st = script.stmts; st; st = st->next) {
    if (st->kind != ST_OUTPUT)
      continue;
    st->out->discard = !strcmp(st->out->name, "/DISCARD/");
    for (struct Stmt *b = st->out->body; b; b = b->next)
      if (b->kind == ST_INPUT)
        collect(b, st->out);
    if (st->out->discard)
      for (struct Stmt *b = st->out->body; b; b = b->next)
        for (size_t i = 0; b->kind == ST_INPUT && i < b->nin; ++i)
          b->in[i]->discarded = 1;
  }
  place_orphans();
  link_outputs();
  for (struct OutSec *o = outputs; o; o = o->next)
    describe(o);
  while (referred(script.stmts))
    ;
  declare(script.stmts);
  declare_bounds();
}

struct OutSec *
output_named(const char *name)
{
  for (struct OutSec *o = outputs; o; o = o->next)
    if (!strcmp(o->name, name))
      return o;
  return NULL;
}

static uint64_t
evaluate(const struct Expr *e, uint64_t dot)
{
  struct Symbol *s;
  struct OutSec *o;
  struct Region *r;
  uint64_t       a, b;

  switch (e->op) {
    case E_NUM:
      return e->num;
    case E_DOT:
      return dot;
    case E_SYM:
      s = symbol_find(e->name);
      if (s && s->kind == SYM_DEFINED)
        return symbol_address(s, 0);
      if (final)
        error("the script uses %s, which nothing defines", e->name);
      return 0;
    case E_NEG:
      return -evaluate(e->a, dot);
    case E_NOT:
      return !evaluate(e->a, dot);
    case E_COMPL:
      return ~evaluate(e->a, dot);
    case E_LAND:
      return evaluate(e->a, dot) && evaluate(e->b, dot);
    case E_LOR:
      return evaluate(e->a, dot) || evaluate(e->b, dot);
    case E_COND:
      return evaluate(evaluate(e->a, dot) ? e->b : e->c, dot);
    case E_ALIGN_DOT:
      return align_up(dot, evaluate(e->a, dot));
    case E_ALIGN:
      a = evaluate(e->a, dot);
      return align_up(a, evaluate(e->b, dot));
    case E_ADDR:
      o = output_named(e->name);
      return o ? o->vma : 0;
    case E_LOADADDR:
      o = output_named(e->name);
      return o ? o->lma : 0;
    case E_SIZEOF:
      o = output_named(e->name);
      return o ? o->size : 0;
    case E_ALIGNOF:
      o = output_named(e->name);
      return o ? o->alignment : 0;
    case E_DEFINED:
      s = symbol_find(e->name);
      return s && s->kind == SYM_DEFINED;
    case E_ABSOLUTE:
      return evaluate(e->a, dot);
    case E_HEADERS:
      return headers_size;
    case E_MAXPAGE:
      return opt.maxpage;
    case E_COMMONPAGE:
      return opt.commonpage;
    case E_ORIGIN:
      r = region_find(e->name);
      return r ? evaluate(r->origin, dot) : 0;
    case E_LENGTH:
      r = region_find(e->name);
      return r ? evaluate(r->length, dot) : 0;
    case E_SEGMENT_START:
      return evaluate(e->a, dot);
    case E_LOG2CEIL:
      for (a = evaluate(e->a, dot), b = 0; b < 63 && (uint64_t)1 << b < a; ++b)
        ;
      return b;
    case E_DATA_ALIGN:
      a = evaluate(e->a, dot);
      return align_up(dot, a) + (dot & (a - 1));
  }
  a = evaluate(e->a, dot);
  b = evaluate(e->b, dot);
  switch (e->op) {
    case E_ADD:
      return a + b;
    case E_SUB:
      return a - b;
    case E_MUL:
      return a * b;
    case E_DIV:
    case E_MOD:
      if (!b) {
        if (final)
          error("the script divides by zero");
        return 0;
      }
      return e->op == E_DIV ? a / b : a % b;
    case E_SHL:
      return b < 64 ? a << b : 0;
    case E_SHR:
      return b < 64 ? a >> b : 0;
    case E_LT:
      return a < b;
    case E_GT:
      return a > b;
    case E_LE:
      return a <= b;
    case E_GE:
      return a >= b;
    case E_EQ:
      return a == b;
    case E_NE:
      return a != b;
    case E_AND:
      return a & b;
    case E_XOR:
      return a ^ b;
    case E_OR:
      return a | b;
    case E_MAX:
      return a > b ? a : b;
    case E_MIN:
      return a < b ? a : b;
  }
  return 0;
}

/* whether e is a plain number, which dot takes as an offset in a section */
static int
is_plain(const struct Expr *e)
{
  if (!e)
    return 1;
  if (e->op == E_DOT || e->op == E_SYM || e->op == E_ADDR || e->op == E_ALIGN_DOT
      || e->op == E_LOADADDR || e->op == E_ABSOLUTE)
    return 0;
  return is_plain(e->a) && is_plain(e->b) && is_plain(e->c);
}

static void
set(uint64_t *to, uint64_t v)
{
  if (*to != v) {
    *to     = v;
    changed = 1;
  }
}

/* a PROVIDE nothing asked for, whose expression may name what is nowhere */
static int
unwanted(const struct Stmt *st)
{
  struct Symbol *s = symbol_find(st->name);

  return st->provide && (!s || !s->script);
}

static void
assign(struct Stmt *st, uint64_t value, struct OutSec *o)
{
  struct Symbol *s = symbol_find(st->name);

  if (!s || !s->script)
    return;
  s->osec = o;
  set(&s->value, value);
}

static void
check(const struct Stmt *st, uint64_t dot)
{
  if (final && !evaluate(st->expr, dot))
    error("%s: %s", st->where, st->name);
}

/* whether the section names input and nothing else */
static int
bare(const struct OutSec *o)
{
  for (struct Stmt *b = o->body; b; b = b->next)
    if (b->kind != ST_INPUT)
      return 0;
  return 1;
}

static void
place(struct OutSec *o, uint64_t *dot)
{
  struct Region *r     = o->region ? region_find(o->region) : NULL;
  int            alloc = !!(o->flags & SHF_ALLOC);
  uint64_t       start = 0, at = 0, align = o->alignment, lma;
  uint64_t       sub = o->subalign ? evaluate(o->subalign, *dot) : 0;

  if (o->align) {
    uint64_t a = evaluate(o->align, *dot);

    if (a > align)
      align = a;
    o->alignment = align;
  }
  if (o->region && !r && final)
    error("there is no memory region %s", o->region);
  if (alloc && !opt.relocatable) {
    if (r && !r->dot)
      r->dot = evaluate(r->origin, *dot);
    start = o->addr ? evaluate(o->addr, *dot) : align_up(r ? r->dot : *dot, align);
  } else if (o->addr) {
    start = evaluate(o->addr, *dot);
  }

  for (struct Stmt *b = o->body; b; b = b->next) {
    uint64_t here = start + at, v;

    switch (b->kind) {
      case ST_ASSIGN:
        if (unwanted(b))
          break;
        v = evaluate(b->expr, here);
        if (strcmp(b->name, ".")) {
          assign(b, v, o);
        } else {
          if (!is_plain(b->expr))
            v -= start;
          if (v < at && final)
            error("%s: the location counter moves backwards in %s", b->where, o->name);
          at = v;
        }
        break;
      case ST_ASSERT:
        check(b, here);
        break;
      case ST_FILL:
        o->fill     = evaluate(b->expr, here);
        o->has_fill = 1;
        break;
      case ST_DATA:
        b->at    = at;
        b->value = evaluate(b->expr, here);
        at += b->width;
        break;
      case ST_INPUT:
        for (size_t i = 0; i < b->nin; ++i) {
          struct InSec *s = b->in[i];
          uint64_t      a = sub ? sub : s->align;

          /* a partial link keeps offsets as they are in the result, which
           * starts at 0 */
          at = align_up(start + at, a) - start;
          set(&s->offset, at);
          at += s->size;
        }
        break;
    }
  }

  set(&o->size, at);
  set(&o->vma, start);
  if (!alloc || opt.relocatable) {
    set(&o->lma, start);
    return;
  }
  if (o->at)
    lma = evaluate(o->at, *dot);
  else if (o->addr)
    lma = start;
  else
    lma = start + load_delta;
  set(&o->lma, lma);
  /* nothing went to the address it names, so the location stays, as after
   * the debugging sections a script puts at 0 */
  if (o->addr && !o->used && !at && bare(o))
    return;
  load_delta = lma - start;
  /* tbss takes addresses only within the tls block */
  if (!((o->flags & SHF_TLS) && o->type == SHT_NOBITS)) {
    *dot = start + at;
    if (r) {
      r->dot = start + at;
      if (final && r->dot > evaluate(r->origin, *dot) + evaluate(r->length, *dot))
        error("%s does not fit in the memory region %s", o->name, r->name);
    }
  }
}

static int
kept(const struct OutSec *o)
{
  return o->used || o->has_data || o->size;
}

static uint32_t
load_flags(const struct OutSec *o)
{
  return PF_R | (o->flags & SHF_WRITE ? PF_W : 0) | (o->flags & SHF_EXECINSTR ? PF_X : 0);
}

static struct Segment *
new_segment(uint32_t type, uint32_t flags, uint64_t align)
{
  struct Segment *s;

  if (nsegment == MAX_SEGMENTS)
    fatal("too many program headers");
  s  = &segment[nsegment++];
  *s = (struct Segment){.type = type, .flags = flags, .align = align};
  return s;
}

static void
cover(struct Segment *s, const struct OutSec *o, int *empty)
{
  uint64_t end = o->vma + o->size;

  if (*empty) {
    s->vma    = o->vma;
    s->lma    = o->lma;
    s->offset = o->offset;
    *empty    = 0;
  }
  if (end - s->vma > s->memsz)
    s->memsz = end - s->vma;
  if (o->type != SHT_NOBITS && o->offset + o->size - s->offset > s->filesz)
    s->filesz = o->offset + o->size - s->offset;
  if (s->type != PT_LOAD && o->alignment > s->align)
    s->align = o->alignment;
}

static void
offsets_of_rest(uint64_t pos)
{
  for (struct OutSec *o = outputs; o; o = o->next)
    if (!(o->flags & SHF_ALLOC) || opt.relocatable) {
      pos       = align_up(pos, o->alignment);
      o->offset = pos;
      if (o->type != SHT_NOBITS)
        pos += o->size;
    }
}

static uint64_t
phdr_size(void)
{
  return arch && arch->wordsize == 4 ? 32 : 56;
}

static uint64_t
ehdr_size(void)
{
  return arch && arch->wordsize == 4 ? 52 : 64;
}

/* a file offset that the loader can map at vma */
static uint64_t
congruent(uint64_t pos, uint64_t vma)
{
  uint64_t page = opt.nmagic || opt.omagic ? 16 : opt.maxpage;

  return pos + ((vma - pos) & (page - 1));
}

/* the program headers of a script that names them */
static uint64_t
segments_named(void)
{
  uint64_t           pos = ehdr_size() + script.nphdr * phdr_size(), end = pos;
  const char *const *use  = NULL;
  int                nuse = 0, empty[MAX_SEGMENTS];

  for (size_t i = 0; i < script.nphdr; ++i) {
    struct PhdrSpec *p = &script.phdr[i];
    struct Segment  *s = new_segment(
        p->type, p->flags ? evaluate(p->flags, 0) : 0, p->type == PT_LOAD ? opt.maxpage : 1
    );

    empty[i] = 1;
    if (p->phdrs && !p->filehdr) {
      s->offset = ehdr_size();
      s->filesz = s->memsz = script.nphdr * phdr_size();
    }
  }
  for (struct OutSec *o = outputs; o; o = o->next) {
    int loaded = -1;

    if (!(o->flags & SHF_ALLOC) || !kept(o))
      continue;
    if (o->nphdr) {
      use  = o->phdr;
      nuse = o->nphdr;
    }
    if (nuse == 1 && !strcmp(use[0], "NONE"))
      nuse = 0;
    for (int k = 0; k < nuse; ++k) {
      size_t i;

      for (i = 0; i < script.nphdr && strcmp(script.phdr[i].name, use[k]); ++i)
        ;
      if (i == script.nphdr)
        fatal("the section %s wants the program header %s, which is not listed", o->name, use[k]);
      if (segment[i].type == PT_LOAD)
        loaded = i;
    }
    if (loaded >= 0 && !empty[loaded])
      o->offset = segment[loaded].offset + (o->vma - segment[loaded].vma);
    else
      o->offset = congruent(pos, o->vma);
    if (o->type != SHT_NOBITS && o->offset + o->size > pos)
      pos = o->offset + o->size;
    for (int k = 0; k < nuse; ++k)
      for (size_t i = 0; i < script.nphdr; ++i)
        if (!strcmp(script.phdr[i].name, use[k])) {
          /* one that holds the headers starts where the file does */
          if (empty[i] && script.phdr[i].filehdr && o->vma >= o->offset) {
            segment[i].vma = o->vma - o->offset;
            segment[i].lma = o->lma - o->offset;
            empty[i]       = 0;
          }
          cover(&segment[i], o, &empty[i]);
          if (!script.phdr[i].flags)
            segment[i].flags |= load_flags(o);
        }
    end = pos;
  }
  return end;
}

static uint64_t
segments_made(void)
{
  struct Segment *load = NULL, *s, *path = NULL;
  uint64_t        pos, end = 0;
  int             empty = 1, nobits = 0, count = 0;
  struct OutSec  *note;

  pos = headers_size;

  /* a loader reads where it was put from the first of the two, and wants both
   * ahead of what is loaded */
  if (interp_section() && interp_section()->out) {
    new_segment(PT_PHDR, PF_R, arch->wordsize);
    path = new_segment(PT_INTERP, PF_R, 1);
  }

  /* a script that leaves room for the headers, and then starts on a later
   * page, still wants them loaded */
  for (struct OutSec *o = outputs; o && !opt.nmagic && !opt.omagic; o = o->next) {
    if (!(o->flags & SHF_ALLOC) || !kept(o))
      continue;
    if ((first_dot & (opt.maxpage - 1)) == headers_size && first_dot >= headers_size
        && o->vma >= first_dot - headers_size + opt.maxpage) {
      load      = new_segment(PT_LOAD, PF_R, opt.maxpage);
      load->vma = load->lma = first_dot - headers_size;
      load->filesz = load->memsz = headers_size;
      end                        = first_dot;
      empty                      = 0;
      ++count;
    }
    break;
  }

  for (struct OutSec *o = outputs; o; o = o->next) {
    uint32_t flags;
    int      tbss = (o->flags & SHF_TLS) && o->type == SHT_NOBITS, start;

    if (!(o->flags & SHF_ALLOC) || !kept(o))
      continue;
    /* what takes no bytes of the file is placed where the file is, and maps
     * nothing: an empty section's page-congruent offset can lie past its end */
    if (tbss || !o->size) {
      o->offset = pos;
      continue;
    }
    flags = load_flags(o);
    /* what shares a page with what went before has to share its segment */
    start = !load
            || (!opt.omagic && (load->flags ^ flags) & (PF_W | PF_X)
                && o->vma / opt.maxpage != (end - 1) / opt.maxpage)
            || o->lma - o->vma != load->lma - load->vma || o->vma < end
            || o->vma >= align_up(end, opt.maxpage) + opt.maxpage
            || (nobits && o->type != SHT_NOBITS);
    if (start) {
      load = new_segment(
          PT_LOAD,
          opt.omagic ? PF_R | PF_W | PF_X : flags,
          opt.nmagic || opt.omagic ? 16 : opt.maxpage
      );
      empty     = 1;
      nobits    = 0;
      o->offset = congruent(pos, o->vma);
      /* the first one maps the headers too when there is room below it */
      if (!count++ && !opt.nmagic && !opt.omagic && (o->vma & (opt.maxpage - 1)) >= headers_size
          && o->vma >= headers_size) {
        uint64_t below = o->vma & (opt.maxpage - 1);

        o->offset    = below;
        load->offset = 0;
        load->vma    = o->vma - below;
        load->lma    = o->lma - below;
        load->filesz = load->memsz = headers_size;
        empty                      = 0;
      }
    } else {
      o->offset = load->offset + (o->vma - load->vma);
    }
    cover(load, o, &empty);
    load->flags |= flags;
    end = o->vma + o->size;
    if (o->type == SHT_NOBITS)
      nobits = 1;
    else
      pos = o->offset + o->size;
  }

  /* the tls block: its template, then what starts as zero */
  s     = NULL;
  empty = 1;
  for (struct OutSec *o = outputs; o; o = o->next)
    if ((o->flags & (SHF_ALLOC | SHF_TLS)) == (SHF_ALLOC | SHF_TLS) && kept(o)) {
      if (!s)
        s = new_segment(PT_TLS, PF_R, 1);
      cover(s, o, &empty);
    }

  note = NULL;
  for (struct OutSec *o = outputs; o; o = o->next) {
    if (!(o->flags & SHF_ALLOC) || !kept(o))
      continue;
    if (o->type != SHT_NOTE) {
      note = NULL;
      continue;
    }
    if (!note || note->alignment != o->alignment) {
      s     = new_segment(PT_NOTE, PF_R, o->alignment);
      empty = 1;
    }
    note = o;
    cover(s, o, &empty);
  }
  if (path) {
    empty = 1;
    cover(path, interp_section()->out, &empty);
  }
  if (dynamic_section() && dynamic_section()->out) {
    s     = new_segment(PT_DYNAMIC, PF_R | PF_W, arch->wordsize);
    empty = 1;
    cover(s, dynamic_section()->out, &empty);
  }
  new_segment(PT_GNU_STACK, PF_R | PF_W | (opt.exec_stack ? PF_X : 0), 16);
  return pos;
}

static struct OutSec *
first_loaded(void)
{
  struct OutSec *o = outputs;

  while (o && !((o->flags & SHF_ALLOC) && kept(o)))
    o = o->next;
  return o;
}

void
layout(void)
{
  int    pass;
  size_t guess = 8;

  for (pass = 0; pass < PASSES; ++pass) {
    uint64_t       dot  = 0, end;
    struct OutSec *last = NULL;

    changed    = 0;
    load_delta = 0;
    first_dot  = 0;
    headers_size =
        opt.relocatable ? 0 : ehdr_size() + (script.nphdr ? script.nphdr : guess) * phdr_size();
    if (!script.has_sections && !opt.relocatable)
      dot = opt.image_base + headers_size;
    for (size_t i = 0; i < script.nregion; ++i)
      script.region[i].dot = 0;
    for (struct Stmt *st = script.stmts; st; st = st->next) {
      switch (st->kind) {
        case ST_ASSIGN:
          if (unwanted(st)) {
            break;
          } else if (!strcmp(st->name, ".")) {
            dot = evaluate(st->expr, dot);
            if (!first_dot)
              first_dot = dot;
          } else {
            /* "name = ." belongs to the section the script just ended, or to
             * the first one when none has */
            assign(
                st,
                evaluate(st->expr, dot),
                st->expr->op != E_DOT ? NULL
                : last                ? last
                                      : first_loaded()
            );
          }
          break;
        case ST_ASSERT:
          check(st, dot);
          break;
        case ST_OUTPUT:
          if (!st->out->discard) {
            place(st->out, &dot);
            if ((st->out->flags & SHF_ALLOC) && kept(st->out))
              last = st->out;
          }
          break;
      }
    }

    nsegment = 0;
    end      = 0;
    if (!opt.relocatable)
      end = script.nphdr ? segments_named() : segments_made();
    offsets_of_rest(opt.relocatable ? ehdr_size() : end);
    if (!opt.relocatable) {
      struct Symbol *s;

      if ((s = symbol_find("__ehdr_start")) && s->script)
        set(&s->value, nsegment && segment[0].type == PT_LOAD ? segment[0].vma : opt.image_base);
      if ((s = symbol_find("__executable_start")) && s->script)
        set(&s->value, nsegment && segment[0].type == PT_LOAD ? segment[0].vma : opt.image_base);
      if ((s = symbol_find("_GLOBAL_OFFSET_TABLE_")) && s->script)
        set(&s->value, got_address());
      for (s = symbols; s; s = s->next) {
        int stop = !strncmp(s->name, "__stop_", 7);

        if (s->script && (stop || !strncmp(s->name, "__start_", 8))) {
          struct OutSec *o = output_named(s->name + (stop ? 7 : 8));

          if (o) {
            s->osec = o;
            set(&s->value, o->vma + (stop ? o->size : 0));
          }
        }
      }
    }
    if (!script.nphdr && !opt.relocatable && nsegment != guess) {
      guess   = nsegment;
      changed = 1;
    }
    if (final)
      break;
    /* one more pass says what the settled one has to say */
    if (!changed)
      final = 1;
  }
  if (pass == PASSES)
    error("the layout does not settle");
  /* a symbol of a section that is left out stays with the one before it, so that it still moves
   * with what is linked */
  for (struct Symbol *s = symbols; s; s = s->next) {
    struct OutSec *before = NULL;

    if (!s->osec || kept(s->osec))
      continue;
    if (s->osec->flags & SHF_ALLOC)
      for (struct OutSec *o = outputs; o && o != s->osec; o = o->next)
        if ((o->flags & SHF_ALLOC) && kept(o))
          before = o;
    s->osec = before;
  }
}

uint64_t
layout_address(const struct InSec *s)
{
  return s->out->vma + s->offset;
}

void
layout_map(const char *path)
{
  FILE *f = strcmp(path, "-") ? fopen(path, "w") : stdout;

  if (!f)
    fatal("cannot write %s:", path);
  fprintf(f, "address          size       section\n");
  for (struct OutSec *o = outputs; o; o = o->next) {
    if (!kept(o))
      continue;
    fprintf(
        f, "%016llx %-10llu %s\n", (unsigned long long)o->vma, (unsigned long long)o->size, o->name
    );
    for (struct Stmt *b = o->body; b; b = b->next)
      for (size_t i = 0; b->kind == ST_INPUT && i < b->nin; ++i)
        fprintf(
            f,
            "%016llx %-10llu   %s %s\n",
            (unsigned long long)layout_address(b->in[i]),
            (unsigned long long)b->in[i]->size,
            b->in[i]->name,
            b->in[i]->obj->name
        );
  }
  if (f != stdout && fclose(f))
    fatal("cannot write %s:", path);
}
