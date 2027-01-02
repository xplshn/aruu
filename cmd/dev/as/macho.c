/* writes a mach-o 64 relocatable object for x86-64, without the headers of
 * a mac, so that any host can make one */

#include "object.h"

#include <string.h>

#define MH_MAGIC_64              0xfeedfacfu
#define CPU_TYPE_X86_64          0x01000007
#define CPU_SUBTYPE_X86_ALL      3
#define MH_OBJECT                1
#define LC_SYMTAB                0x2
#define LC_DYSYMTAB              0xb
#define LC_SEGMENT_64            0x19
#define LC_BUILD_VERSION         0x32
#define PLATFORM_MACOS           1
#define MINOS                    0x000e0000
#define SDK                      0x000e0500
#define S_ZEROFILL               0x1
#define S_ATTR_PURE_INSTRUCTIONS 0x80000000u
#define S_ATTR_SOME_INSTRUCTIONS 0x400
#define N_EXT                    0x01
#define N_PEXT                   0x10
#define N_ABS                    0x02
#define N_SECT                   0x0e
#define N_WEAK_DEF               0x80
#define N_WEAK_REF               0x40

#define HEADER_SIZE   32
#define SEGMENT_SIZE  72
#define SECTION_SIZE  80
#define BUILD_SIZE    24
#define SYMTAB_SIZE   24
#define DYSYMTAB_SIZE 80

/* the mach-o type for an elf x86-64 relocation, -1 if there is none. pcrel
 * and length go out through the other arguments */
static int
type_of(int elf, int *pcrel, int *length)
{
  *pcrel  = 1;
  *length = 2;
  switch (elf) {
    case 1: /* 64 */
      *pcrel  = 0;
      *length = 3;
      return 0; /* unsigned */
    case 10:    /* 32 */
    case 11:    /* 32s */
      *pcrel = 0;
      return 0;
    case 2:     /* pc32 */
      return 1; /* signed */
    case 4:     /* plt32 */
      return 2; /* branch */
    case 9:     /* gotpcrel */
    case 41:    /* and its relaxable forms */
    case 42:
      return 3; /* got load */
    case RELOC_TLVP:
      return 9; /* tlv */
    default:
      return -1;
  }
}

static void
fixed(struct Out *o, const char *s, size_t n)
{
  size_t len = strlen(s);

  out(o, s, len < n ? len : n);
  if (len < n)
    out(o, NULL, n - len);
}

static int
exported(const struct Symbol *s)
{
  return s->binding > BIND_LOCAL || (!s->defined && !s->common && s->referenced);
}

/* a label that no name precedes in its section has nothing to be an offset
 * from, so the section itself is what gets relocated */
static int
by_section(const struct Symbol *s)
{
  return s->frag && !s->frag->atom && !exported(s) && !s->common
         && (anonymous(s) || s->name->chars[0] == 'L');
}

/* 0 local, 1 defined for others, 2 undefined, -1 not in the object */
static int
group(const struct Symbol *s)
{
  if (s->common)
    return 2;
  if (exported(s))
    return s->defined ? 1 : 2;
  /* a mac assembler keeps to itself the labels that start with L */
  if (!s->defined || by_section(s) || ((anonymous(s) || s->name->chars[0] == 'L') && !s->keep))
    return -1;
  return 0;
}

static uint32_t
log2_of(uint64_t n)
{
  uint32_t l = 0;

  while (n > 1) {
    n >>= 1;
    ++l;
  }
  return l;
}

int
write_macho(FILE *f)
{
  struct Out o = {0}, symtab = {0}, strtab = {0};
  uint32_t   nsec = 0, count = 0, ngroup[3] = {0};
  uint64_t   addr = 0, data_off, cmds, *address, *offset, *reloff, vmsize, filesize = 0, at;

  for (struct Section *s = sections; s; s = s->next)
    s->index = ++nsec;
  address  = calloc_or_die((nsec + 1) * sizeof(*address));
  offset   = calloc_or_die((nsec + 1) * sizeof(*offset));
  reloff   = calloc_or_die((nsec + 1) * sizeof(*reloff));
  cmds     = SEGMENT_SIZE + SECTION_SIZE * nsec + BUILD_SIZE + SYMTAB_SIZE + DYSYMTAB_SIZE;
  data_off = HEADER_SIZE + cmds;

  /* sections that occupy the file come first in the one segment */
  for (int bss = 0; bss < 2; ++bss)
    for (struct Section *s = sections; s; s = s->next) {
      if ((s->type == SEC_NOBITS) != bss)
        continue;
      addr              = ALIGN(addr, s->align);
      address[s->index] = addr;
      addr += s->size;
      if (!bss) {
        offset[s->index] = data_off + address[s->index];
        filesize         = addr;
      }
    }
  vmsize = addr;

  out(&strtab, NULL, 1);
  for (int g = 0; g < 3; ++g)
    for (struct Symbol *s = symbols; s; s = s->next) {
      struct Place p    = place(s);
      int          type = 0, sect = 0, desc = 0;
      uint64_t     value = 0;

      if (group(s) != g)
        continue;
      if (s->common) {
        type  = N_EXT;
        value = s->common_size;
        desc  = log2_of(s->common_align) << 8;
      } else if (p.defined && p.section) {
        type  = N_SECT;
        sect  = p.section->index;
        value = address[sect] + p.value;
      } else if (p.defined) {
        type  = N_ABS;
        value = p.value;
      }
      if (g)
        type |= N_EXT;
      if (s->visibility == VIS_HIDDEN)
        type |= N_PEXT;
      if (s->binding == BIND_WEAK)
        desc |= p.defined ? N_WEAK_DEF : N_WEAK_REF;
      out_le(&symtab, out_name(&strtab, s->name), 4);
      out_le(&symtab, type, 1);
      out_le(&symtab, sect, 1);
      out_le(&symtab, desc, 2);
      out_le(&symtab, value, 8);
      s->index = count++;
      ++ngroup[g];
    }

  /* mach-o keeps each addend in the field it relocates */
  for (struct Section *s = sections; s; s = s->next)
    for (size_t i = 0; i < s->nreloc; ++i) {
      const struct Reloc *r = &s->reloc[i];
      int                 pcrel, length;
      uint64_t            v;

      if (type_of(r->type, &pcrel, &length) < 0) {
        as_error("a relocation mach-o cannot express");
        return 1;
      }
      if (by_section(r->sym)) {
        v = address[r->sym->section->index] + symbol_address(r->sym) + r->addend;
        if (pcrel)
          v -= address[s->index] + r->at;
      } else
        v = r->addend + (pcrel ? 4 : 0);
      for (int b = 0; s->data && b < 1 << length; ++b)
        s->data[r->at + b] = v >> (8 * b);
    }

  out_le(&o, MH_MAGIC_64, 4);
  out_le(&o, CPU_TYPE_X86_64, 4);
  out_le(&o, CPU_SUBTYPE_X86_ALL, 4);
  out_le(&o, MH_OBJECT, 4);
  out_le(&o, 4, 4);
  out_le(&o, cmds, 4);
  out_le(&o, 0, 8);

  /* the relocations and then the symbols follow the sections */
  at = ALIGN(data_off + filesize, 8);
  for (struct Section *s = sections; s; s = s->next)
    if (s->nreloc) {
      reloff[s->index] = at;
      at += 8 * s->nreloc;
    }

  out_le(&o, LC_SEGMENT_64, 4);
  out_le(&o, SEGMENT_SIZE + SECTION_SIZE * nsec, 4);
  out(&o, NULL, 16);
  out_le(&o, 0, 8);
  out_le(&o, vmsize, 8);
  out_le(&o, data_off, 8);
  out_le(&o, filesize, 8);
  out_le(&o, 7, 4);
  out_le(&o, 7, 4);
  out_le(&o, nsec, 4);
  out_le(&o, 0, 4);
  for (struct Section *s = sections; s; s = s->next) {
    uint32_t flags = 0;

    if (s->type == SEC_NOBITS)
      flags = S_ZEROFILL;
    else if (s->flags & SEC_EXEC)
      flags = S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS;
    fixed(&o, s->name->chars, 16);
    fixed(&o, s->segment ? s->segment : "__DATA", 16);
    out_le(&o, address[s->index], 8);
    out_le(&o, s->size, 8);
    out_le(&o, offset[s->index], 4);
    out_le(&o, log2_of(s->align), 4);
    out_le(&o, reloff[s->index], 4);
    out_le(&o, s->nreloc, 4);
    out_le(&o, flags, 4);
    out(&o, NULL, 12);
  }

  out_le(&o, LC_BUILD_VERSION, 4);
  out_le(&o, BUILD_SIZE, 4);
  out_le(&o, PLATFORM_MACOS, 4);
  out_le(&o, MINOS, 4);
  out_le(&o, SDK, 4);
  out_le(&o, 0, 4);
  out_le(&o, LC_SYMTAB, 4);
  out_le(&o, SYMTAB_SIZE, 4);
  out_le(&o, at, 4);
  out_le(&o, count, 4);
  out_le(&o, at + symtab.n, 4);
  out_le(&o, strtab.n, 4);
  out_le(&o, LC_DYSYMTAB, 4);
  out_le(&o, DYSYMTAB_SIZE, 4);
  out_le(&o, 0, 4);
  out_le(&o, ngroup[0], 4);
  out_le(&o, ngroup[0], 4);
  out_le(&o, ngroup[1], 4);
  out_le(&o, ngroup[0] + ngroup[1], 4);
  out_le(&o, ngroup[2], 4);
  out(&o, NULL, DYSYMTAB_SIZE - 8 - 6 * 4);

  for (struct Section *s = sections; s; s = s->next)
    if (s->data) {
      out(&o, NULL, offset[s->index] - o.n);
      out(&o, s->data, s->size);
    }
  out_pad(&o, 8);
  for (struct Section *s = sections; s; s = s->next)
    /* by descending address, as the linker of a mac expects */
    for (size_t i = s->nreloc; i-- > 0;) {
      const struct Reloc *r = &s->reloc[i];
      int                 pcrel, length, type;

      type = type_of(r->type, &pcrel, &length);
      /* signed_1, _2 and _4 say what follows the field */
      if (type == 1 && r->trail)
        type = r->trail == 1 ? 6 : r->trail == 2 ? 7 : 8;
      int local = by_section(r->sym);

      out_le(&o, r->at, 4);
      out_le(
          &o,
          ((local ? r->sym->section->index : r->sym->index) & 0xffffff) | (uint32_t)pcrel << 24
              | (uint32_t)length << 25 | (uint32_t)!local << 27 | (uint32_t)type << 28,
          4
      );
    }
  out(&o, symtab.b, symtab.n);
  out(&o, strtab.b, strtab.n);
  return as_errors() ? 1 : out_write(&o, f);
}
