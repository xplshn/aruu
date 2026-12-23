/* what elf.c and macho.c share */

#include "object.h"

#include <string.h>

void
out(struct Out *o, const void *p, size_t n)
{
  if (o->n + n > o->cap) {
    o->cap = 2 * (o->n + n) + 1024;
    o->b   = realloc_or_die(o->b, o->cap);
  }
  if (p)
    memcpy(o->b + o->n, p, n);
  else
    memset(o->b + o->n, 0, n);
  o->n += n;
}

void
out_le(struct Out *o, uint64_t v, int n)
{
  uint8_t b[8];

  for (int i = 0; i < n; ++i, v >>= 8)
    b[i] = v;
  out(o, b, n);
}

void
out_pad(struct Out *o, size_t align)
{
  out(o, NULL, ALIGN(o->n, align) - o->n);
}

size_t
out_name(struct Out *o, const struct Name *name)
{
  size_t at = o->n;

  out(o, name->chars, name->bytes);
  out(o, NULL, 1);
  return at;
}

int
out_write(const struct Out *o, FILE *f)
{
  return fwrite(o->b, 1, o->n, f) == o->n && fflush(f) == 0 ? 0 : 1;
}

int
anonymous(const struct Symbol *s)
{
  return s->name->bytes >= 2 && s->name->chars[0] == '.' && s->name->chars[1] == 'L';
}

struct Place
place(const struct Symbol *s)
{
  struct Place p = {.of = s};
  struct Value v;

  if (s->equ) {
    if (!expr_value(s->equ, &v, 1) || v.sub)
      return p;
    if (!v.add) {
      p.value   = v.num;
      p.defined = 1;
      return p;
    }
    p = place(v.add);
    p.value += v.num;
    /* its own type and size win over those of what it names */
    if (s->type != TYPE_NONE || s->size)
      p.of = s;
    return p;
  }
  if (s->defined) {
    p.section = s->section;
    p.value   = symbol_address(s);
    p.defined = 1;
  }
  return p;
}
