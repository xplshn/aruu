/* the sections as lists of fragments. most bytes are known when read; what
 * depends on an address (alignment, branch reach, .org) is its own fragment
 * and is settled by layout() */

#include "as.h"

#include <stdlib.h>
#include <string.h>

/* no layout needs this many passes unless it cannot settle */
#define PASSES_MAX 1000

struct Section         *sections, *current;
static struct Section **tail = &sections;
static struct Section  *previous;
static struct Vector   *stack;
static struct Table     table;
/* elf rules, else those of mach-o */
static int elf;

static int
starts(const char *name, const char *prefix)
{
  size_t n = strlen(prefix);

  return strncmp(name, prefix, n) == 0 && (!name[n] || name[n] == '.');
}

/* what a name says about its section when the directive does not */
static void
defaults(const char *name, int *flags, int *type)
{
  static const struct {
    const char *name;
    int         flags, type;
  } known[] = {
      {".text", SEC_ALLOC | SEC_EXEC, SEC_PROGBITS},
      {".init", SEC_ALLOC | SEC_EXEC, SEC_PROGBITS},
      {".fini", SEC_ALLOC | SEC_EXEC, SEC_PROGBITS},
      {".data", SEC_ALLOC | SEC_WRITE, SEC_PROGBITS},
      {".bss", SEC_ALLOC | SEC_WRITE, SEC_NOBITS},
      {".rodata", SEC_ALLOC, SEC_PROGBITS},
      {".tdata", SEC_ALLOC | SEC_WRITE | SEC_TLS, SEC_PROGBITS},
      {".tbss", SEC_ALLOC | SEC_WRITE | SEC_TLS, SEC_NOBITS},
      {".init_array", SEC_ALLOC | SEC_WRITE, SEC_INIT_ARRAY},
      {".fini_array", SEC_ALLOC | SEC_WRITE, SEC_FINI_ARRAY},
      {".preinit_array", SEC_ALLOC | SEC_WRITE, SEC_PREINIT_ARRAY},
      {".note", 0, SEC_NOTE},
  };
  int f = 0, t = SEC_PROGBITS;

  for (size_t i = 0; i < ARRAY_SIZE(known); ++i)
    if (starts(name, known[i].name)) {
      f = known[i].flags;
      t = known[i].type;
      break;
    }
  if (*flags < 0)
    *flags = f;
  if (*type < 0)
    *type = t;
}

struct Section *
section_get(const char *name, const char *segment, int flags, int type, uint32_t entsize)
{
  const struct Name *key;
  struct Section    *s;

  if (segment) {
    char *both = JOIN_PATHS(segment, name);

    key = alloc_name(both, NULL, 0);
  } else {
    key = alloc_name(name, NULL, 1);
  }
  if (!table.entries)
    table_init(&table);
  if ((s = table_get(&table, key))) {
    /* what one of its definitions asks to be kept keeps all of it */
    if (flags > 0)
      s->flags |= flags & SEC_RETAIN;
    return s;
  }
  defaults(name, &flags, &type);
  s              = calloc_or_die(sizeof(*s));
  s->name        = segment ? alloc_name(name, NULL, 1) : key;
  s->segment     = segment ? strdup(segment) : NULL;
  s->flags       = flags;
  s->type        = type;
  s->entsize     = entsize;
  s->align       = 1;
  s->sym.name    = alloc_cname("");
  s->sym.section = s;
  s->sym.type    = TYPE_SECTION;
  s->sym.binding = BIND_LOCAL;
  table_put(&table, key, s);
  *tail = s;
  tail  = &s->next;
  return s;
}

void
section_switch(struct Section *s)
{
  previous = current;
  current  = s;
}

void
section_previous(void)
{
  if (previous)
    section_switch(previous);
}

void
section_push(struct Section *s)
{
  if (!stack)
    stack = new_vector();
  vec_push(stack, previous);
  vec_push(stack, current);
  section_switch(s);
}

void
section_pop(void)
{
  if (!stack || !stack->len) {
    as_error(".popsection without .pushsection");
    return;
  }
  current  = vec_pop(stack);
  previous = vec_pop(stack);
}

struct Frag *
frag_new(enum FragKind kind)
{
  struct Frag *f = calloc_or_die(sizeof(*f));

  f->kind = kind;
  f->atom = current->atoms;
  f->loc  = source_loc();
  f->unit = 1;
  if (current->last)
    current->last->next = f;
  else
    current->first = f;
  current->last = f;
  return f;
}

static struct Frag *
bytes(void)
{
  if (current->last && current->last->kind == FRAG_BYTES)
    return current->last;
  return frag_new(FRAG_BYTES);
}

struct Frag *
frag_here(uint64_t *off)
{
  struct Frag *f = bytes();

  *off = f->n;
  return f;
}

static void
grow(struct Frag *f, size_t n)
{
  if (f->n + n > f->cap) {
    f->cap = 2 * (f->n + n) + 32;
    f->b   = realloc_or_die(f->b, f->cap);
  }
}

uint8_t *
emit(size_t n)
{
  struct Frag *f = bytes();
  uint8_t     *p;

  grow(f, n);
  p = f->b + f->n;
  memset(p, 0, n);
  f->n += n;
  return p;
}

static void
put(uint8_t *p, uint64_t v, int n)
{
  for (int i = 0; i < n; ++i, v >>= 8)
    p[i] = v;
}

void
emit_value(uint64_t v, int n)
{
  put(emit(n), v, n);
}

void
fixup_add(struct Frag *f, const struct Fixup *x)
{
  if (f->nfix == f->fixcap) {
    f->fixcap = 2 * f->fixcap + 4;
    f->fix    = realloc_or_die(f->fix, f->fixcap * sizeof(*f->fix));
  }
  f->fix[f->nfix++] = *x;
}

void
emit_align(uint64_t align, uint64_t value, int has_value, uint64_t max)
{
  struct Frag *f;

  if (!align)
    return;
  if (!IS_POWER_OF_2(align)) {
    as_error("alignment is not a power of two");
    return;
  }
  if (align > current->align)
    current->align = align;
  f            = frag_new(FRAG_ALIGN);
  f->align     = align;
  f->value     = value;
  f->has_value = has_value;
  f->bits      = code_bits;
  f->max       = max;
}

void
symbol_label(struct Symbol *s)
{
  if (s->defined) {
    as_error("%.*s is already defined", NAMES(s->name));
    return;
  }
  /* a mach-o linker moves apart what each name starts */
  if (s->name->chars[0] != 'L' && !(s->name->bytes > 2 && !memcmp(s->name->chars, ".L", 2))) {
    ++current->atoms;
    frag_new(FRAG_BYTES);
  }
  s->section = current;
  s->frag    = frag_here(&s->off);
  s->defined = 1;
}

uint64_t
symbol_address(const struct Symbol *s)
{
  return s->frag ? s->frag->addr + s->off : 0;
}

/* a symbol of this section that nothing outside can replace */
static int
local_to(const struct Symbol *s, const struct Section *sec)
{
  return s->frag && s->section == sec && s->binding <= BIND_LOCAL && !s->common;
}

static int
fits(int64_t v, int size, int pcrel)
{
  int64_t min, max;

  if (size >= 8)
    return 1;
  min = -((int64_t)1 << (8 * size - 1));
  max = pcrel ? -min - 1 : ((int64_t)1 << (8 * size)) - 1;
  return v >= min && v <= max;
}

/* whether the distance from a fragment to s is settled here. a mach-o linker
 * moves apart what each name starts, and only within one is it known */
static int
settled(const struct Symbol *s, const struct Section *sec, const struct Frag *from)
{
  if (elf)
    return local_to(s, sec);
  return s->frag && s->section == sec && s->binding != BIND_WEAK && !s->common
         && s->frag->atom == from->atom;
}

/* whether a jump to s is settled here: gas for x86 takes a global that cannot be
 * replaced, short of being asked for the plt */
static int
jumps_to(const struct Symbol *s, const struct Section *sec, const struct Frag *from)
{
  const struct Fixup *x = &from->fix[0];

  if (settled(s, sec, from))
    return arch->settles(x);
  return arch->binds_globals && elf && !x->suffix && s->frag && s->section == sec
         && s->binding == BIND_GLOBAL && !s->common;
}

static void
encode_branch(struct Frag *f)
{
  struct Code code;

  if (!arch->encode(f->inst, f->longform, &code))
    code.n = code.nfix = 0;
  f->n = f->nfix = 0;
  grow(f, code.n);
  memcpy(f->b, code.b, code.n);
  f->n = code.n;
  for (int i = 0; i < code.nfix; ++i) {
    code.fix[i].loc = f->loc;
    fixup_add(f, &code.fix[i]);
  }
}

static int64_t
offset_value(const struct Section *sec, const struct Frag *f)
{
  struct Value v;

  if (!expr_value(f->expr, &v, 1) || v.sub || (v.add && v.add->section != sec))
    return -1;
  return (v.add ? symbol_address(v.add) : 0) + v.num;
}

static int
leb(uint8_t *out, uint64_t v, int sign, int min)
{
  int n = 0, more = 1;

  while (more) {
    uint8_t byte = v & 0x7f;

    v    = sign ? (uint64_t)((int64_t)v >> 7) : v >> 7;
    more = sign ? !((v == 0 && !(byte & 0x40)) || (v == UINT64_MAX && (byte & 0x40))) : v != 0;
    if (n + 1 < min)
      more = 1;
    if (out)
      out[n] = byte | (more ? 0x80 : 0);
    ++n;
  }
  return n;
}

static uint64_t
length(const struct Section *sec, struct Frag *f)
{
  struct Value v;
  int64_t      n;

  switch (f->kind) {
    case FRAG_BYTES:
    case FRAG_BRANCH:
      return f->n;
    case FRAG_ALIGN:
      n = -f->addr & (f->align - 1);
      return f->max && (uint64_t)n > f->max ? 0 : n;
    case FRAG_ORG:
      n = offset_value(sec, f);
      return n < (int64_t)f->addr ? 0 : n - f->addr;
    case FRAG_FILL:
      if (!expr_value(f->expr, &v, 1) || v.add || v.sub || v.num < 0)
        return 0;
      return v.num * f->unit;
    case FRAG_LEB:
      if (!expr_value(f->expr, &v, 1) || v.add || v.sub)
        return 1;
      /* it only grows, so that the passes settle */
      return leb(NULL, v.num, f->sign, f->len);
  }
  return 0;
}

/* what an alignment on the way leaves of a shift, as gas reckons it */
static int64_t
carried(const struct Frag *from, const struct Frag *to, int64_t stretch)
{
  for (const struct Frag *f = from; f && f != to && stretch; f = f->next)
    if (f->kind == FRAG_ALIGN)
      stretch -= stretch % (int64_t)f->align;
    else if (f->kind == FRAG_ORG)
      stretch = 0;
  return stretch;
}

/* whether a short branch gets to its target. a target that this pass has
 * not reached yet is where the last one left it, shifted as far as we are */
static int
reaches(const struct Section *sec, const struct Frag *f, int pass, int64_t stretch)
{
  const struct Fixup *x = &f->fix[0];
  struct Value        v;
  int64_t             to;

  if (!expr_value(x->expr, &v, 1) || v.sub || !v.add || !jumps_to(v.add, sec, f))
    return 0;
  to = symbol_address(v.add) + v.num;
  if (v.add->frag->pass != pass)
    to += stretch > 0 && v.add->frag->region != f->region ? carried(f, v.add->frag, stretch)
                                                          : stretch;
  to -= (int64_t)(f->addr + x->at + x->end);
  if (x->field) {
    uint8_t scratch[CODE_MAX] = {0};

    return arch->patch(scratch, to, x);
  }
  return fits(to, x->size, 1);
}

static void
settle(void)
{
  /* the first pass only finds the addresses */
  for (int pass = 1; pass < PASSES_MAX; ++pass) {
    int changed = pass == 1;

    for (struct Section *s = sections; s; s = s->next) {
      uint64_t addr    = 0;
      int64_t  stretch = 0;

      for (struct Frag *f = s->first; f; f = f->next) {
        uint64_t len;

        stretch = addr - f->addr;
        changed |= f->addr != addr;
        f->addr = addr;
        f->pass = pass;
        if (f->kind == FRAG_BRANCH && pass > 1 && !f->longform && f->nfix
            && !reaches(s, f, pass, stretch)) {
          f->longform = 1;
          encode_branch(f);
        }
        len = length(s, f);
        changed |= f->len != len;
        f->len = len;
        addr += len;
      }
      s->size = addr;
    }
    if (!changed)
      return;
  }
  as_error("the layout does not settle");
}

static void
relocate(struct Section *s, uint64_t at, struct Symbol *sym, int64_t addend, int type, int trail)
{
  struct Reloc *r;

  if (arch->tls_reloc(type))
    sym->type = TYPE_TLS;
  /* a local symbol need not reach the object when its section can stand for it */
  /* an offset into a merged section names what to merge only when it is 0 */
  if (elf && sym->frag && local_to(sym, sym->section) && arch->sectionable(type)
      && !(sym->section->flags & SEC_TLS) && (!addend || !(sym->section->flags & SEC_MERGE))) {
    addend += symbol_address(sym);
    sym = &sym->section->sym;
  }
  sym->keep       = 1;
  sym->referenced = 1;
  if (s->nreloc == s->reloccap) {
    s->reloccap = 2 * s->reloccap + 16;
    s->reloc    = realloc_or_die(s->reloc, s->reloccap * sizeof(*s->reloc));
  }
  r         = &s->reloc[s->nreloc++];
  r->at     = at;
  r->sym    = sym;
  r->addend = addend;
  r->type   = type;
  r->trail  = trail;
}

static void
apply(struct Section *s, struct Frag *f, const struct Fixup *x)
{
  struct Fixup use = *x;
  struct Value v;
  uint64_t     at = f->addr + x->at;
  int64_t      num;
  int          type;

  if (!expr_value(x->expr, &v, 1)) {
    as_error_at(x->loc, "the value cannot be worked out");
    return;
  }
  num = v.num;
  if (v.sub) {
    /* sym - here is relative to the field */
    if (!v.add || x->pcrel || !v.sub->frag || v.sub->section != s) {
      as_error_at(x->loc, "a difference of symbols needs both in one section");
      return;
    }
    num += at - symbol_address(v.sub);
    use.pcrel  = 1;
    use.branch = 0;
    use.end    = 0;
  }
  if (use.pcrel && v.add
      && (f->kind == FRAG_BRANCH ? jumps_to(v.add, s, f)
                                 : settled(v.add, s, f) && arch->settles(&use))) {
    num += symbol_address(v.add) - (at + use.end);
    v.add = NULL;
  } else if (use.pcrel && !v.add && use.branch) {
    as_error_at(x->loc, "a branch needs a symbol");
    return;
  }
  /* only a name that others see can need the plt */
  if (elf && use.branch && v.add && v.add->frag && local_to(v.add, v.add->section))
    use.branch = 0;
  if (!v.add) {
    uint8_t scratch[CODE_MAX];

    if (use.field ? !arch->patch(s->data ? s->data + at : scratch, num, &use)
                  : !fits(num, use.size, use.pcrel)) {
      as_error_at(x->loc, "value out of range");
      return;
    }
    if (s->data && !use.field)
      put(s->data + at, num, use.size);
    return;
  }
  if ((type = arch->reloc(&use)) < 0) {
    as_error_at(x->loc, "no relocation of this width");
    return;
  }
  relocate(
      s,
      at,
      v.add,
      num + use.skew - (use.pcrel ? use.end : 0),
      type,
      use.pcrel ? use.end - use.size : 0
  );
}

static void
fill(struct Section *s, struct Frag *f)
{
  uint8_t     *p = s->data + f->addr;
  struct Value v;

  switch (f->kind) {
    case FRAG_BYTES:
    case FRAG_BRANCH:
      if (f->n)
        memcpy(p, f->b, f->n);
      break;
    case FRAG_ALIGN:
      if (!f->has_value && (s->flags & SEC_EXEC))
        arch->nops(p, f->len, f->bits);
      else
        memset(p, f->value, f->len);
      break;
    case FRAG_ORG:
      memset(p, f->value, f->len);
      break;
    case FRAG_FILL:
      for (uint64_t i = 0; i < f->len; ++i)
        p[i] = f->value >> (8 * (i % f->unit));
      break;
    case FRAG_LEB:
      if (expr_value(f->expr, &v, 1) && !v.add && !v.sub)
        leb(p, v.num, f->sign, f->len);
      break;
  }
}

static void
check(const struct Section *s, const struct Frag *f)
{
  struct Value v;

  switch (f->kind) {
    case FRAG_ORG:
      if (offset_value(s, f) < (int64_t)f->addr)
        as_error_at(f->loc, ".org cannot go back");
      break;
    case FRAG_FILL:
    case FRAG_LEB:
      if (!expr_value(f->expr, &v, 1) || v.add || v.sub || (f->kind == FRAG_FILL && v.num < 0))
        as_error_at(f->loc, "a number is needed here");
      break;
    default:
      break;
  }
  if (s->type == SEC_NOBITS) {
    int set = f->nfix || (f->has_value && f->value) || (f->kind == FRAG_FILL && f->value);

    for (size_t i = 0; i < f->n && !set; ++i)
      set = f->b[i] != 0;
    if (set)
      as_error_at(f->loc, "%.*s holds no bytes", NAMES(s->name));
  }
}

static void
start(void)
{
  for (struct Section *s = sections; s; s = s->next) {
    int region = 0;

    for (struct Frag *f = s->first; f; f = f->next) {
      f->region = region;
      if (f->kind == FRAG_ALIGN || f->kind == FRAG_ORG)
        ++region;
      if (f->kind == FRAG_BRANCH)
        encode_branch(f);
    }
  }
}

void
layout(int for_elf)
{
  elf = for_elf;
  start();
  settle();
  for (struct Section *s = sections; s; s = s->next) {
    if (s->type != SEC_NOBITS)
      s->data = calloc_or_die(s->size ? s->size : 1);
    for (struct Frag *f = s->first; f; f = f->next) {
      check(s, f);
      if (!s->data)
        continue;
      fill(s, f);
      for (size_t i = 0; i < f->nfix; ++i)
        apply(s, f, &f->fix[i]);
    }
  }
}
