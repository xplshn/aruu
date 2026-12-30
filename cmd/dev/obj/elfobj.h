/* an elf file taken apart to be read or changed and written again, for nm,
 * readelf, objcopy and objtool. both classes, little endian */

#ifndef ARUU_DEV_OBJ_ELFOBJ_H
#define ARUU_DEV_OBJ_ELFOBJ_H

#include "../elffmt.h"

#include <stddef.h>
#include <stdint.h>

struct ElfSection {
  char    *name;
  uint32_t type, link, info;
  uint64_t flags, addr, off, size, align, entsize;
  /* null for what takes no room in the file */
  unsigned char *data;
  int            drop;
  uint32_t       index; /* where it goes when written */
};

struct ElfSymbol {
  char    *name;
  uint64_t value, size;
  uint8_t  bind, type, other;
  /* null where shndx says what it is instead of where */
  struct ElfSection *sec;
  uint32_t           shndx;
  int                drop;
  uint32_t           index;
};

struct ElfSegment {
  uint32_t type, flags;
  uint64_t off, vaddr, paddr, filesz, memsz, align;
};

struct ElfReloc {
  uint64_t off;
  uint32_t sym, type;
  int64_t  addend; /* 0 in a section of the kind without */
};

struct Elf {
  const char *path;
  int         wide; /* of 64 bits */
  uint16_t    type, machine;
  uint32_t    flags;
  uint64_t    entry;
  uint8_t     osabi, abiversion;

  struct ElfSection **sec; /* 0 is the null section */
  size_t              nsec;
  /* as the file numbers them, 0 the null symbol; added ones come last */
  struct ElfSymbol **sym;
  size_t             nsym;
  struct ElfSegment *seg;
  size_t             nseg;
  struct ElfSection *symtab; /* or null */

  const unsigned char *image; /* the file as it was read */
  size_t               size;
};

/* the section of the section names */
#define ELF_SHSTRTAB ".shstrtab"

static inline int
elf_undefined(const struct ElfSymbol *s)
{
  return !s->sec && s->shndx == SHN_UNDEF;
}

static inline int
elf_is_reloc(const struct ElfSection *s)
{
  return s->type == SHT_RELA || s->type == SHT_REL;
}

/* the segment whose bytes in the file hold those of the section, or null */
const struct ElfSegment *elf_segment_of(const struct Elf *, const struct ElfSection *);

/* all say what is wrong and end the program. the image given to elf_parse stays
 * with the object, and path is what an error names it by */
struct Elf    *elf_read(const char *path);
struct Elf    *elf_parse(const char *path, const unsigned char *image, size_t size);
void           elf_write(struct Elf *, const char *path);
/* the bytes of the object as a file */
unsigned char *elf_pack(struct Elf *, size_t *size);

struct ElfSection *elf_section(const struct Elf *, const char *name);
struct ElfSection *elf_add_section(struct Elf *, const char *name, uint32_t type, uint64_t flags,
                                   uint64_t size, uint64_t align, uint64_t entsize);
struct ElfSymbol  *elf_add_symbol(struct Elf *, const char *name, struct ElfSection *,
                                  uint8_t bind, uint8_t type);
/* symbol i as a symbol table of the file holds it, the dynamic one too. its
 * name points into the string table */
struct ElfSymbol elf_symbol_in(const struct Elf *, const struct ElfSection *table, size_t i);
/* the symbol that stands for the section, made when there is none */
size_t elf_section_symbol(struct Elf *, struct ElfSection *);

/* the relocations of a section of them */
size_t             elf_nrelocs(const struct Elf *, const struct ElfSection *);
struct ElfReloc    elf_reloc(const struct Elf *, const struct ElfSection *, size_t);
void               elf_set_reloc(const struct Elf *, struct ElfSection *, size_t, struct ElfReloc);
void               elf_add_reloc(struct Elf *, struct ElfSection *, struct ElfReloc);
/* a new section for the relocations of target, of the kind with addends */
struct ElfSection *elf_add_relocs(struct Elf *, struct ElfSection *target);
/* the section of the relocations that apply to target, or null */
struct ElfSection *elf_relocs_of(const struct Elf *, const struct ElfSection *target);

uint64_t elf_get(const unsigned char *, int bytes);
void     elf_put(unsigned char *, int bytes, uint64_t);

#endif /* ARUU_DEV_OBJ_ELFOBJ_H */
