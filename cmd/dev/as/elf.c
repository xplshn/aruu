/* writes an elf relocatable object, of 64 bits or for i386 */

#include "../elffmt.h"
#include "object.h"

#include <string.h>

#define EM_386 3

/* the width of an address, and what follows from it */
#define WORD     (elf32 ? 4 : 8)
#define SYM_SIZE (elf32 ? 16 : 24)
/* i386 keeps its addends in the section, where the others have a field */
#define RELOC_SIZE (elf32 ? 8 : 24)
#define SHDR_SIZE  (elf32 ? 40 : 64)
#define EHDR_SIZE  (elf32 ? 52 : 64)

struct Header {
  uint32_t name, type, link, info;
  uint64_t flags, offset, size, align, entsize;
};

static void
header(struct Out *o, const struct Header *h)
{
  out_le(o, h->name, 4);
  out_le(o, h->type, 4);
  out_le(o, h->flags, WORD);
  out_le(o, 0, WORD);
  out_le(o, h->offset, WORD);
  out_le(o, h->size, WORD);
  out_le(o, h->link, 4);
  out_le(o, h->info, 4);
  out_le(o, h->align, WORD);
  out_le(o, h->entsize, WORD);
}

static void
entry(
    struct Out *o,
    uint32_t    name,
    int         bind,
    int         type,
    int         vis,
    uint32_t    shndx,
    uint64_t    value,
    uint64_t    size
)
{
  out_le(o, name, 4);
  if (elf32) {
    out_le(o, value, 4);
    out_le(o, size, 4);
  }
  out_le(o, bind << 4 | type, 1);
  out_le(o, vis, 1);
  out_le(o, shndx, 2);
  if (!elf32) {
    out_le(o, value, 8);
    out_le(o, size, 8);
  }
}

/* the binding in the object, -1 to leave the symbol out */
static int
binding(const struct Symbol *s)
{
  int defined = s->defined || s->common;

  if (s->binding > BIND_LOCAL)
    return s->binding;
  if (!defined)
    return s->referenced ? BIND_GLOBAL : -1;
  if (anonymous(s) && !s->keep)
    return -1;
  return BIND_LOCAL;
}

static void
symbol(struct Out *symtab, struct Out *strtab, struct Symbol *s, int bind, uint32_t *count)
{
  struct Place p     = place(s);
  int          type  = s->type != TYPE_NONE ? s->type : p.of->type;
  int64_t      size  = 0;
  uint32_t     shndx = 0;
  struct Expr *e     = s->size ? s->size : p.of->size;

  if (e && !expr_constant(e, &size)) {
    struct Value v;

    /* a size is of what this object holds, where an alias that another may
     * replace still has its place */
    int ok = expr_value(e, &v, 1);

    if (ok && v.add && v.sub) {
      struct Place a = place(v.add), b = place(v.sub);

      if (a.defined && b.defined && a.section == b.section) {
        v.num += a.value - b.value;
        v.add = v.sub = NULL;
      }
    }
    if (ok && !v.add && !v.sub)
      size = v.num;
    else
      as_error("the size of %.*s is not a number", NAMES(s->name));
  }
  if (s->common) {
    shndx   = SHN_COMMON;
    p.value = s->common_align;
    size    = s->common_size;
  } else if (p.defined) {
    shndx = p.section ? p.section->index : SHN_ABS;
    if (type == TYPE_NONE && p.section && (p.section->flags & SEC_TLS))
      type = TYPE_TLS;
  } else if (s->equ) {
    if (bind != BIND_LOCAL)
      as_error("%.*s names a symbol this file does not define", NAMES(s->name));
    return;
  }
  s->index = (*count)++;
  entry(symtab, out_name(strtab, s->name), bind, type, s->visibility, shndx, p.value, size);
}

/* the addends of a section, written where an i386 linker reads them */
static void
addends(struct Section *s)
{
  for (size_t i = 0; s->data && i < s->nreloc; ++i) {
    const struct Reloc *r = &s->reloc[i];
    int                 n = arch->width(r->type);

    for (int j = 0; j < n; ++j)
      s->data[r->at + j] = (uint64_t)r->addend >> (8 * j);
  }
}

/* a retained section and an indirect function are of an extension to the format, which a linker
 * honours only where the header names the system that has it, and drops without a word elsewhere */
static int
osabi(void)
{
  int extended = 0;

  for (struct Section *s = sections; s; s = s->next)
    extended |= (s->flags & SEC_RETAIN) != 0;
  for (struct Symbol *s = symbols; s; s = s->next)
    extended |= s->type == TYPE_IFUNC;
  if (!extended)
    return ELFOSABI_NONE;
  return TC_ELF_OSABI != ELFOSABI_NONE ? TC_ELF_OSABI : ELFOSABI_GNU;
}

int
write_elf(FILE *f)
{
  struct Out     o = {0}, symtab = {0}, strtab = {0}, names = {0};
  struct Header  h;
  struct Header *head;
  uint32_t       nsec = 1, nrela = 0, count = 1, locals, symtab_index;
  uint64_t       shoff;

  for (struct Section *s = sections; s; s = s->next) {
    s->index = nsec++;
    nrela += s->nreloc > 0;
  }
  if (nsec + nrela + 3 >= SHN_LORESERVE) {
    as_error("too many sections");
    return 1;
  }
  head         = calloc_or_die((nsec + nrela + 3) * sizeof(*head));
  symtab_index = nsec + nrela;

  out(&strtab, NULL, 1);
  out(&names, NULL, 1);
  entry(&symtab, 0, 0, 0, 0, 0, 0, 0);
  for (struct Symbol *s = symbols; s; s = s->next)
    if (s->type == TYPE_FILE)
      symbol(&symtab, &strtab, s, BIND_LOCAL, &count);
  for (struct Section *s = sections; s; s = s->next)
    if (s->sym.keep) {
      s->sym.index = count++;
      entry(&symtab, 0, BIND_LOCAL, TYPE_SECTION, 0, s->index, 0, 0);
    }
  for (struct Symbol *s = symbols; s; s = s->next)
    if (binding(s) == BIND_LOCAL && s->type != TYPE_FILE)
      symbol(&symtab, &strtab, s, BIND_LOCAL, &count);
  locals = count;
  for (struct Symbol *s = symbols; s; s = s->next)
    if (binding(s) > BIND_LOCAL)
      symbol(&symtab, &strtab, s, binding(s), &count);

  out(&o, NULL, EHDR_SIZE);
  for (struct Section *s = sections; s; s = s->next) {
    h         = (struct Header){0};
    h.name    = out_name(&names, s->name);
    h.type    = s->type;
    h.flags   = s->flags;
    h.align   = s->align;
    h.size    = s->size;
    h.entsize = s->entsize;
    if (elf32)
      addends(s);
    if (s->data) {
      out_pad(&o, s->align);
      h.offset = o.n;
      out(&o, s->data, s->size);
    } else {
      h.offset = o.n;
    }
    head[s->index] = h;
  }
  nrela = nsec;
  for (struct Section *s = sections; s; s = s->next) {
    char *name;
    int   prefix;

    if (!s->nreloc)
      continue;
    name   = malloc_or_die(s->name->bytes + 6);
    prefix = elf32 ? 4 : 5;
    memcpy(name, ".rela", prefix);
    memcpy(name + prefix, s->name->chars, s->name->bytes);
    name[prefix + s->name->bytes] = 0;
    out_pad(&o, WORD);
    h         = (struct Header){0};
    h.name    = out_name(&names, alloc_name(name, NULL, 0));
    h.type    = elf32 ? SHT_REL : SHT_RELA;
    h.flags   = SHF_INFO_LINK;
    h.offset  = o.n;
    h.size    = s->nreloc * RELOC_SIZE;
    h.link    = symtab_index;
    h.info    = s->index;
    h.align   = WORD;
    h.entsize = RELOC_SIZE;
    for (size_t i = 0; i < s->nreloc; ++i) {
      const struct Reloc *r = &s->reloc[i];

      if (r->type == RELOC_TLVP)
        as_error("@tlvp is for mach-o");
      out_le(&o, r->at, WORD);
      if (elf32) {
        out_le(&o, r->sym->index << 8 | (uint32_t)r->type, 4);
      } else {
        out_le(&o, (uint64_t)r->sym->index << 32 | (uint32_t)r->type, 8);
        out_le(&o, r->addend, 8);
      }
    }
    head[nrela++] = h;
  }

  out_pad(&o, WORD);
  head[symtab_index] = (struct Header){
      .name    = out_name(&names, alloc_cname(".symtab")),
      .type    = SHT_SYMTAB,
      .offset  = o.n,
      .size    = symtab.n,
      .link    = symtab_index + 1,
      .info    = locals,
      .align   = WORD,
      .entsize = SYM_SIZE,
  };
  out(&o, symtab.b, symtab.n);
  head[symtab_index + 1] = (struct Header){
      .name   = out_name(&names, alloc_cname(".strtab")),
      .type   = SHT_STRTAB,
      .offset = o.n,
      .size   = strtab.n,
      .align  = 1,
  };
  out(&o, strtab.b, strtab.n);
  head[symtab_index + 2] = (struct Header){
      .name   = out_name(&names, alloc_cname(".shstrtab")),
      .type   = SHT_STRTAB,
      .offset = o.n,
      .align  = 1,
  };
  head[symtab_index + 2].size = names.n;
  out(&o, names.b, names.n);
  out_pad(&o, WORD);
  shoff = o.n;
  for (uint32_t i = 0; i < symtab_index + 3; ++i)
    header(&o, &head[i]);

  /* the header goes in front, over the room left for it */
  {
    struct Out e = {0};

    out(&e, elf32 ? "\177ELF\1\1\1" : "\177ELF\2\1\1", 7);
    out_le(&e, osabi(), 1);
    out(&e, NULL, 8);
    out_le(&e, 1, 2); /* relocatable */
    out_le(&e, elf32 ? EM_386 : arch->machine, 2);
    out_le(&e, 1, 4);
    out_le(&e, 0, WORD);
    out_le(&e, 0, WORD);
    out_le(&e, shoff, WORD);
    out_le(&e, arch->eflags, 4);
    out_le(&e, EHDR_SIZE, 2);
    out_le(&e, 0, 2);
    out_le(&e, 0, 2);
    out_le(&e, SHDR_SIZE, 2);
    out_le(&e, symtab_index + 3, 2);
    out_le(&e, symtab_index + 2, 2);
    memcpy(o.b, e.b, e.n);
  }
  return as_errors() ? 1 : out_write(&o, f);
}
