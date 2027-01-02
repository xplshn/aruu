/* the global symbols of the link and which definition each one is */

#include "ld.h"

#include <string.h>

struct Symbol         *symbols;
static struct Symbol **last = &symbols;

static struct {
  struct Symbol **slot;
  size_t          cap, n;
} table;

static struct {
  struct Symbol **s;
  size_t          n, done, cap;
} wanted;

static size_t
hash(const char *s)
{
  size_t h = 2166136261u;

  for (; *s; ++s)
    h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}

/* the slot that holds name, or the free one where it goes */
static struct Symbol **
slot_of(struct Symbol **slot, size_t cap, const char *name)
{
  size_t i = hash(name) & (cap - 1);

  while (slot[i] && strcmp(slot[i]->name, name))
    i = (i + 1) & (cap - 1);
  return &slot[i];
}

static void
grow(void)
{
  size_t          cap  = table.cap ? 2 * table.cap : 1 << 10;
  struct Symbol **slot = ecalloc(cap, sizeof(*slot));

  for (size_t i = 0; i < table.cap; ++i)
    if (table.slot[i])
      *slot_of(slot, cap, table.slot[i]->name) = table.slot[i];
  free(table.slot);
  table.slot = slot;
  table.cap  = cap;
}

struct Symbol *
symbol_find(const char *name)
{
  return table.cap ? *slot_of(table.slot, table.cap, name) : NULL;
}

struct Symbol *
symbol_get(const char *name)
{
  struct Symbol **p, *s;

  if (2 * table.n >= table.cap)
    grow();
  p = slot_of(table.slot, table.cap, name);
  if (*p)
    return *p;
  s          = ecalloc(1, sizeof(*s));
  s->name    = name;
  s->binding = STB_WEAK; /* until something asks for more */
  *p         = s;
  *last      = s;
  last       = &s->next;
  ++table.n;
  return s;
}

static void
want(struct Symbol *s)
{
  if (wanted.n == wanted.cap) {
    wanted.cap = 2 * wanted.cap + 64;
    wanted.s   = ereallocarray(wanted.s, wanted.cap, sizeof(*wanted.s));
  }
  wanted.s[wanted.n++] = s;
}

void
symbol_require(struct Symbol *s, struct Object *o)
{
  s->ref        = 1;
  s->strong_ref = 1;
  if (s->kind == SYM_SHARED)
    s->binding = STB_GLOBAL;
  if (s->kind == SYM_UNDEF || s->kind == SYM_LAZY) {
    s->binding = STB_GLOBAL;
    if (!s->obj || s->kind == SYM_LAZY)
      s->obj = o;
    if (s->archive)
      want(s);
  }
}

void
symbol_lazy(const char *name, struct Archive *ar, size_t member)
{
  struct Symbol *s = symbol_get(name);

  /* the first archive that has it is the one */
  if ((s->kind != SYM_UNDEF && s->kind != SYM_LAZY) || s->archive)
    return;
  s->kind    = SYM_LAZY;
  s->archive = ar;
  s->member  = member;
  if (s->strong_ref)
    want(s);
}

/* a name only a shared object has, weak until something needs it */
void
symbol_shared(const char *name, int type)
{
  struct Symbol *s = symbol_get(name);

  if (s->kind != SYM_UNDEF)
    return;
  s->kind    = SYM_SHARED;
  s->type    = type;
  s->binding = s->strong_ref ? STB_GLOBAL : STB_WEAK;
}

/* the most constraining visibility wins: internal, hidden, protected */
static void
narrow(struct Symbol *s, int visibility)
{
  if (visibility && (!s->visibility || visibility < s->visibility))
    s->visibility = visibility;
}

static void
define(
    struct Symbol *s,
    struct Object *o,
    int            kind,
    int            binding,
    int            type,
    uint32_t       shndx,
    uint64_t       value,
    uint64_t       size
)
{
  s->kind    = kind;
  s->obj     = o;
  s->binding = binding == STB_WEAK ? STB_WEAK : STB_GLOBAL;
  s->type    = type;
  s->size    = size;
  s->sec     = NULL;
  s->value   = value;
  if (kind == SYM_COMMON) {
    s->align = value;
    s->value = 0;
    s->type  = STT_OBJECT;
  } else if (shndx != SHN_ABS) {
    s->sec = &o->sec[shndx];
  }
}

struct Symbol *
symbol_add(
    struct Object *o,
    const char    *name,
    int            binding,
    int            type,
    int            visibility,
    uint32_t       shndx,
    uint64_t       value,
    uint64_t       size
)
{
  struct Symbol *s    = symbol_get(name);
  int            weak = binding == STB_WEAK;

  narrow(s, visibility);
  if (opt.exclude_libs && o->member && shndx != SHN_UNDEF)
    narrow(s, STV_HIDDEN);
  /* a definition in a group that lost refers to the one that was kept */
  if (shndx != SHN_UNDEF && shndx != SHN_ABS && shndx != SHN_COMMON && o->sec[shndx].discarded)
    shndx = SHN_UNDEF;

  if (shndx == SHN_UNDEF) {
    s->ref = 1;
    if (!s->obj)
      s->obj = o;
    if (!s->type)
      s->type = type;
    if (!weak)
      symbol_require(s, o);
    return s;
  }
  if (shndx == SHN_COMMON) {
    if (s->kind == SYM_COMMON) {
      if (size > s->size) {
        s->size = size;
        s->obj  = o;
      }
      if (value > s->align)
        s->align = value;
    } else if (s->kind != SYM_DEFINED || s->binding == STB_WEAK) {
      define(s, o, SYM_COMMON, binding, type, shndx, value, size);
    }
    return s;
  }
  if (s->kind == SYM_UNDEF || s->kind == SYM_LAZY || s->kind == SYM_SHARED
      || (!weak && s->binding == STB_WEAK)) {
    define(s, o, SYM_DEFINED, binding, type, shndx, value, size);
  } else if (!weak && s->kind == SYM_COMMON) {
    define(s, o, SYM_DEFINED, binding, type, shndx, value, size);
  } else if (!weak && binding != STB_GNU_UNIQUE && !opt.allow_multiple) {
    error("%s: %s is already defined in %s", o->name, name, s->obj ? s->obj->name : "the script");
  }
  return s;
}

void
symbols_resolve(void)
{
  while (wanted.done < wanted.n) {
    struct Symbol *s = wanted.s[wanted.done++];

    if (s->kind == SYM_LAZY)
      input_member(s->archive, s->member);
  }
}

uint64_t
section_address(const struct InSec *s, uint64_t offset)
{
  if (s->merged) {
    size_t lo = 0, hi = s->npiece;

    while (hi - lo > 1) {
      size_t mid = (lo + hi) / 2;

      if (s->piece[mid].from <= offset)
        lo = mid;
      else
        hi = mid;
    }
    offset += s->piece[lo].to - s->piece[lo].from;
    s = s->merged;
  }
  return s->out ? layout_address(s) + offset : 0;
}

uint64_t
symbol_address(const struct Symbol *s, int64_t addend)
{
  if (!s->sec)
    return s->value + addend;
  /* the addend of a section symbol says which piece is meant */
  if (s->type == STT_SECTION && s->sec->merged)
    return section_address(s->sec, s->value + addend);
  return section_address(s->sec, s->value) + addend;
}
