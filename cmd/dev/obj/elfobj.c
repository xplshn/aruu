/* see LICENSE file for copyright and license details */

#include "elfobj.h"

#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* the two classes differ in the width of words and, for symbols, in the
 * order of the fields. these give the place and width of each */
enum {
  EH_TYPE,
  EH_MACHINE,
  EH_ENTRY,
  EH_PHOFF,
  EH_SHOFF,
  EH_FLAGS,
  EH_PHENTSIZE,
  EH_PHNUM,
  EH_SHENTSIZE,
  EH_SHNUM,
  EH_SHSTRNDX,
  EH_SIZE
};
enum {
  SH_NAME,
  SH_TYPE,
  SH_FLAGS,
  SH_ADDR,
  SH_OFFSET,
  SH_SIZE_,
  SH_LINK,
  SH_INFO,
  SH_ALIGN,
  SH_ENTSIZE,
  SH_SIZE
};
enum { ST_NAME, ST_VALUE, ST_SIZE_, ST_INFO, ST_OTHER, ST_SHNDX, ST_SIZE };
enum { PH_TYPE, PH_FLAGS, PH_OFFSET, PH_VADDR, PH_PADDR, PH_FILESZ, PH_MEMSZ, PH_ALIGN, PH_SIZE };

struct Field {
  uint8_t at, width;
};

static const struct Field ehfields[2][EH_SIZE + 1] = {
    {{16, 2},
     {18, 2},
     {24, 4},
     {28, 4},
     {32, 4},
     {36, 4},
     {42, 2},
     {44, 2},
     {46, 2},
     {48, 2},
     {50, 2},
     {52, 0}},
    {{16, 2},
     {18, 2},
     {24, 8},
     {32, 8},
     {40, 8},
     {48, 4},
     {54, 2},
     {56, 2},
     {58, 2},
     {60, 2},
     {62, 2},
     {64, 0}},
};
static const struct Field shfields[2][SH_SIZE + 1] = {
    {{0, 4}, {4, 4}, {8, 4}, {12, 4}, {16, 4}, {20, 4}, {24, 4}, {28, 4}, {32, 4}, {36, 4}, {40, 0}
    },
    {{0, 4}, {4, 4}, {8, 8}, {16, 8}, {24, 8}, {32, 8}, {40, 4}, {44, 4}, {48, 8}, {56, 8}, {64, 0}
    },
};
static const struct Field stfields[2][ST_SIZE + 1] = {
    {{0, 4}, {4, 4}, {8, 4}, {12, 1}, {13, 1}, {14, 2}, {16, 0}},
    {{0, 4}, {8, 8}, {16, 8}, {4, 1}, {5, 1}, {6, 2}, {24, 0}},
};
static const struct Field phfields[2][PH_SIZE + 1] = {
    {{0, 4}, {24, 4}, {4, 4}, {8, 4}, {12, 4}, {16, 4}, {20, 4}, {28, 4}, {32, 0}},
    {{0, 4}, {4, 4}, {8, 8}, {16, 8}, {24, 8}, {32, 8}, {40, 8}, {48, 8}, {56, 0}},
};

uint64_t
elf_get(const unsigned char *p, int bytes)
{
  uint64_t v = 0;

  while (bytes)
    v = v << 8 | p[--bytes];
  return v;
}

void
elf_put(unsigned char *p, int bytes, uint64_t v)
{
  for (int i = 0; i < bytes; ++i, v >>= 8)
    p[i] = v;
}

static uint64_t
get(const unsigned char *p, const struct Field *f)
{
  return elf_get(p + f->at, f->width);
}

static void
put(unsigned char *p, const struct Field *f, uint64_t v)
{
  elf_put(p + f->at, f->width, v);
}

static void
bad(const char *path, const char *what)
{
  eprintf("%s: %s: %s\n", argv0, path, what);
}

static const unsigned char *
at(const struct Elf *e, uint64_t off, uint64_t len)
{
  /* an empty section takes no bytes, so its offset may lie past the end, as the linker writes it */
  if (len == 0)
    return e->image + (off > e->size ? e->size : off);
  if (off > e->size || len > e->size - off)
    bad(e->path, "cut short or damaged");
  return e->image + off;
}

static const char *
string(const struct Elf *e, const struct ElfSection *s, uint64_t off)
{
  if (!s->data || off >= s->size || !memchr(s->data + off, 0, s->size - off))
    bad(e->path, "a name is outside its string table");
  return (const char *)s->data + off;
}

static unsigned char *
slurp(const char *path, size_t *size)
{
  FILE          *f = fopen(path, "rb");
  unsigned char *p = NULL;
  size_t         n = 0, cap = 1 << 16, got;

  if (!f)
    eprintf("%s: %s:", argv0, path);
  p = emalloc(cap);
  while ((got = fread(p + n, 1, cap - n, f))) {
    n += got;
    if (n == cap)
      p = erealloc(p, cap *= 2);
  }
  if (ferror(f))
    eprintf("%s: %s:", argv0, path);
  fclose(f);
  *size = n;
  return p;
}

struct ElfSymbol
elf_symbol_in(const struct Elf *e, const struct ElfSection *tab, size_t i)
{
  const struct Field  *f     = stfields[e->wide];
  size_t               entry = f[ST_SIZE].at;
  struct ElfSymbol     s     = {0};
  const unsigned char *p;
  unsigned             info;

  if (tab->link >= e->nsec || tab->size % entry || i >= tab->size / entry)
    bad(e->path, "a damaged symbol table");
  p       = tab->data + i * entry;
  info    = get(p, &f[ST_INFO]);
  s.name  = (char *)string(e, e->sec[tab->link], get(p, &f[ST_NAME]));
  s.value = get(p, &f[ST_VALUE]);
  s.size  = get(p, &f[ST_SIZE_]);
  s.bind  = info >> 4;
  s.type  = info & 0xf;
  s.other = get(p, &f[ST_OTHER]);
  s.shndx = get(p, &f[ST_SHNDX]);
  if (s.shndx == SHN_XINDEX) {
    const struct ElfSection *ext = NULL;

    for (size_t k = 1; k < e->nsec; ++k)
      if (e->sec[k]->type == SHT_SYMTAB_SHNDX && e->sec[k]->link < e->nsec
          && e->sec[e->sec[k]->link] == tab)
        ext = e->sec[k];
    if (!ext || (i + 1) * 4 > ext->size)
      bad(e->path, "a section number is missing");
    s.shndx = elf_get(ext->data + i * 4, 4);
  } else if (s.shndx >= SHN_LORESERVE) {
    return s;
  }
  if (s.shndx >= e->nsec)
    bad(e->path, "a symbol of no section");
  if (s.shndx)
    s.sec = e->sec[s.shndx];
  return s;
}

static void
read_symbols(struct Elf *e)
{
  if (!e->symtab)
    return;
  e->nsym = e->symtab->size / stfields[e->wide][ST_SIZE].at;
  e->sym  = ereallocarray(NULL, e->nsym ? e->nsym : 1, sizeof(*e->sym));
  for (size_t i = 0; i < e->nsym; ++i) {
    struct ElfSymbol *s = e->sym[i] = ecalloc(1, sizeof(*s));

    *s      = elf_symbol_in(e, e->symtab, i);
    s->name = estrdup(s->name);
  }
}

struct Elf *
elf_parse(const char *path, const unsigned char *image, size_t size)
{
  struct Elf          *e = ecalloc(1, sizeof(*e));
  const struct Field  *eh, *sh, *ph;
  const unsigned char *h;
  uint64_t             shoff, shnum, shstrndx, phoff, phnum;
  int                  shent, phent;

  e->path  = path;
  e->image = image;
  e->size  = size;
  if (e->size < 52 || memcmp(e->image, "\177ELF", 4))
    bad(path, "not an elf file");
  if (e->image[4] != ELFCLASS32 && e->image[4] != ELFCLASS64)
    bad(path, "of no class known");
  if (e->image[5] != ELFDATA2LSB)
    bad(path, "big endian files are not read");
  e->wide       = e->image[4] == ELFCLASS64;
  e->osabi      = e->image[7];
  e->abiversion = e->image[8];
  eh            = ehfields[e->wide];
  sh            = shfields[e->wide];
  ph            = phfields[e->wide];
  h             = at(e, 0, eh[EH_SIZE].at);
  e->type       = get(h, &eh[EH_TYPE]);
  e->machine    = get(h, &eh[EH_MACHINE]);
  e->flags      = get(h, &eh[EH_FLAGS]);
  e->entry      = get(h, &eh[EH_ENTRY]);
  shoff         = get(h, &eh[EH_SHOFF]);
  shnum         = get(h, &eh[EH_SHNUM]);
  shstrndx      = get(h, &eh[EH_SHSTRNDX]);
  shent         = sh[SH_SIZE].at;
  if (shoff && get(h, &eh[EH_SHENTSIZE]) != (uint64_t)shent)
    bad(path, "section headers of an unknown size");
  /* numbers too large for the header are in the null section */
  if (shoff && !shnum)
    shnum = get(at(e, shoff, shent), &sh[SH_SIZE_]);
  if (shoff && shstrndx == SHN_XINDEX)
    shstrndx = get(at(e, shoff, shent), &sh[SH_LINK]);

  e->nsec = shnum;
  e->sec  = ereallocarray(NULL, shnum ? shnum : 1, sizeof(*e->sec));
  for (size_t i = 0; i < shnum; ++i) {
    const unsigned char *p = at(e, shoff + i * shent, shent);
    struct ElfSection   *s = e->sec[i] = ecalloc(1, sizeof(*s));

    s->info    = get(p, &sh[SH_INFO]);
    s->type    = get(p, &sh[SH_TYPE]);
    s->link    = get(p, &sh[SH_LINK]);
    s->flags   = get(p, &sh[SH_FLAGS]);
    s->addr    = get(p, &sh[SH_ADDR]);
    s->off     = get(p, &sh[SH_OFFSET]);
    s->size    = get(p, &sh[SH_SIZE_]);
    s->align   = get(p, &sh[SH_ALIGN]);
    s->entsize = get(p, &sh[SH_ENTSIZE]);
    s->index   = get(p, &sh[SH_NAME]);
    if (i && s->type != SHT_NOBITS)
      s->data = memcpy(emalloc(s->size ? s->size : 1), at(e, s->off, s->size), s->size);
    if (s->type == SHT_SYMTAB)
      e->symtab = s;
  }
  for (size_t i = 0; i < shnum; ++i) {
    if (shstrndx >= shnum)
      bad(path, "no section names");
    e->sec[i]->name  = estrdup(i ? string(e, e->sec[shstrndx], e->sec[i]->index) : "");
    e->sec[i]->index = i;
  }

  phoff = get(h, &eh[EH_PHOFF]);
  phnum = get(h, &eh[EH_PHNUM]);
  phent = ph[PH_SIZE].at;
  if (phnum && get(h, &eh[EH_PHENTSIZE]) != (uint64_t)phent)
    bad(path, "program headers of an unknown size");
  e->nseg = phnum;
  e->seg  = ereallocarray(NULL, phnum ? phnum : 1, sizeof(*e->seg));
  for (size_t i = 0; i < phnum; ++i) {
    const unsigned char *p = at(e, phoff + i * phent, phent);
    struct ElfSegment   *g = &e->seg[i];

    g->type   = get(p, &ph[PH_TYPE]);
    g->flags  = get(p, &ph[PH_FLAGS]);
    g->off    = get(p, &ph[PH_OFFSET]);
    g->vaddr  = get(p, &ph[PH_VADDR]);
    g->paddr  = get(p, &ph[PH_PADDR]);
    g->filesz = get(p, &ph[PH_FILESZ]);
    g->memsz  = get(p, &ph[PH_MEMSZ]);
    g->align  = get(p, &ph[PH_ALIGN]);
  }
  read_symbols(e);
  return e;
}

struct Elf *
elf_read(const char *path)
{
  size_t         size;
  unsigned char *image = slurp(path, &size);

  return elf_parse(path, image, size);
}

struct ElfSection *
elf_section(const struct Elf *e, const char *name)
{
  for (size_t i = 1; i < e->nsec; ++i)
    if (!e->sec[i]->drop && strcmp(e->sec[i]->name, name) == 0)
      return e->sec[i];
  return NULL;
}

struct ElfSection *
elf_add_section(
    struct Elf *e,
    const char *name,
    uint32_t    type,
    uint64_t    flags,
    uint64_t    size,
    uint64_t    align,
    uint64_t    entsize
)
{
  struct ElfSection *s = ecalloc(1, sizeof(*s));

  s->name           = estrdup(name);
  s->type           = type;
  s->flags          = flags;
  s->size           = size;
  s->align          = align;
  s->entsize        = entsize;
  s->data           = ecalloc(1, size ? size : 1);
  s->index          = e->nsec;
  e->sec            = ereallocarray(e->sec, e->nsec + 1, sizeof(*e->sec));
  e->sec[e->nsec++] = s;
  return s;
}

struct ElfSymbol *
elf_add_symbol(struct Elf *e, const char *name, struct ElfSection *sec, uint8_t bind, uint8_t type)
{
  struct ElfSymbol *s = ecalloc(1, sizeof(*s));

  s->name           = estrdup(name);
  s->sec            = sec;
  s->bind           = bind;
  s->type           = type;
  e->sym            = ereallocarray(e->sym, e->nsym + 1, sizeof(*e->sym));
  e->sym[e->nsym++] = s;
  return s;
}

size_t
elf_section_symbol(struct Elf *e, struct ElfSection *sec)
{
  for (size_t i = 1; i < e->nsym; ++i)
    if (e->sym[i]->type == STT_SECTION && e->sym[i]->sec == sec)
      return i;
  elf_add_symbol(e, "", sec, STB_LOCAL, STT_SECTION);
  return e->nsym - 1;
}

static int
relocsize(const struct Elf *e, const struct ElfSection *s)
{
  return (e->wide ? 8 : 4) * (s->type == SHT_RELA ? 3 : 2);
}

size_t
elf_nrelocs(const struct Elf *e, const struct ElfSection *s)
{
  return s->size / relocsize(e, s);
}

struct ElfReloc
elf_reloc(const struct Elf *e, const struct ElfSection *s, size_t i)
{
  const unsigned char *p    = s->data + i * relocsize(e, s);
  int                  w    = e->wide ? 8 : 4;
  uint64_t             info = elf_get(p + w, w);
  struct ElfReloc      r    = {0};

  r.off  = elf_get(p, w);
  r.sym  = e->wide ? info >> 32 : info >> 8;
  r.type = e->wide ? (uint32_t)info : info & 0xff;
  if (s->type == SHT_RELA)
    r.addend = e->wide ? (int64_t)elf_get(p + 2 * w, w) : (int32_t)elf_get(p + 2 * w, w);
  return r;
}

void
elf_set_reloc(const struct Elf *e, struct ElfSection *s, size_t i, struct ElfReloc r)
{
  unsigned char *p = s->data + i * relocsize(e, s);
  int            w = e->wide ? 8 : 4;

  elf_put(p, w, r.off);
  elf_put(p + w, w, e->wide ? (uint64_t)r.sym << 32 | r.type : r.sym << 8 | r.type);
  if (s->type == SHT_RELA)
    elf_put(p + 2 * w, w, r.addend);
}

void
elf_add_reloc(struct Elf *e, struct ElfSection *s, struct ElfReloc r)
{
  int size = relocsize(e, s);

  s->data = erealloc(s->data, s->size + size);
  s->size += size;
  elf_set_reloc(e, s, elf_nrelocs(e, s) - 1, r);
}

struct ElfSection *
elf_add_relocs(struct Elf *e, struct ElfSection *target)
{
  size_t             n    = strlen(target->name) + sizeof(".rela");
  char              *name = emalloc(n);
  struct ElfSection *s;

  snprintf(name, n, ".rela%s", target->name);
  s          = elf_add_section(e, name, SHT_RELA, SHF_INFO_LINK, 0, e->wide ? 8 : 4, 0);
  s->entsize = relocsize(e, s);
  s->link    = e->symtab->index;
  s->info    = target->index;
  free(name);
  return s;
}

const struct ElfSegment *
elf_segment_of(const struct Elf *e, const struct ElfSection *s)
{
  for (size_t i = 0; i < e->nseg; ++i) {
    const struct ElfSegment *g = &e->seg[i];

    if (s->type != SHT_NOBITS && s->off >= g->off && s->off + s->size <= g->off + g->filesz)
      return g;
  }
  return NULL;
}

struct ElfSection *
elf_relocs_of(const struct Elf *e, const struct ElfSection *target)
{
  for (size_t i = 1; i < e->nsec; ++i)
    if (elf_is_reloc(e->sec[i]) && !e->sec[i]->drop && e->sec[i]->info < e->nsec
        && e->sec[e->sec[i]->info] == target)
      return e->sec[i];
  return NULL;
}

/* the bytes of a string table being made */
struct Strings {
  unsigned char *data;
  size_t         len, cap;
};

static uint32_t
intern(struct Strings *s, const char *name)
{
  size_t n = strlen(name) + 1, at = s->len;

  if (!*name && s->len)
    return 0;
  while (s->len + n > s->cap)
    s->data = erealloc(s->data, s->cap = s->cap ? s->cap * 2 : 256);
  memcpy(s->data + at, name, n);
  s->len += n;
  return at;
}

/* gives the kept sections their numbers, and drops what is of one that is
 * not kept */
static size_t
number_sections(struct Elf *e)
{
  size_t n = 1;

  for (size_t i = 1; i < e->nsec; ++i) {
    struct ElfSection *s = e->sec[i];

    if (elf_is_reloc(s) && !(s->flags & SHF_ALLOC)
        && ((s->info < e->nsec && e->sec[s->info]->drop) || !e->symtab || e->symtab->drop))
      s->drop = 1;
    /* both count symbols by number, and neither is needed */
    if (s->type == SHT_SYMTAB_SHNDX || s->type == SHT_LLVM_ADDRSIG)
      s->drop = 1;
  }
  for (size_t i = 1; i < e->nsec; ++i)
    if (!e->sec[i]->drop)
      e->sec[i]->index = n++;
  if (n >= SHN_LORESERVE)
    bad(e->path, "more sections than this writes");
  return n;
}

/* the symbol table again, locals first, and every number that names a symbol
 * or a section with what it is now */
static void
write_symbols(struct Elf *e, struct Strings *names)
{
  const struct Field *f     = stfields[e->wide];
  int                 entry = f[ST_SIZE].at;
  struct ElfSection  *tab   = e->symtab;
  uint32_t            n     = 1, locals;
  unsigned char      *data;

  if (!tab || tab->drop)
    return;
  for (size_t i = 1; i < e->nsym; ++i) {
    struct ElfSymbol *s = e->sym[i];

    if (s->sec && s->sec->drop)
      s->drop = 1;
    s->index = 0;
  }
  for (size_t i = 1; i < e->nsym; ++i)
    if (!e->sym[i]->drop && e->sym[i]->bind == STB_LOCAL)
      e->sym[i]->index = n++;
  locals = n;
  for (size_t i = 1; i < e->nsym; ++i)
    if (!e->sym[i]->drop && e->sym[i]->bind != STB_LOCAL)
      e->sym[i]->index = n++;

  data = ecalloc(n, entry);
  intern(names, "");
  for (size_t i = 1; i < e->nsym; ++i) {
    const struct ElfSymbol *s = e->sym[i];
    unsigned char          *p = data + (size_t)s->index * entry;

    if (s->drop)
      continue;
    put(p, &f[ST_NAME], intern(names, s->name));
    put(p, &f[ST_VALUE], s->value);
    put(p, &f[ST_SIZE_], s->size);
    put(p, &f[ST_INFO], s->bind << 4 | s->type);
    put(p, &f[ST_OTHER], s->other);
    put(p, &f[ST_SHNDX], s->sec ? s->sec->index : s->shndx);
  }

  for (size_t i = 1; i < e->nsec; ++i) {
    struct ElfSection *s = e->sec[i];

    if (s->drop || !s->data || e->sec[s->link] != tab)
      continue;
    if (elf_is_reloc(s)) {
      for (size_t k = 0; k < elf_nrelocs(e, s); ++k) {
        struct ElfReloc r = elf_reloc(e, s, k);

        if (!r.sym)
          continue;
        if (r.sym >= e->nsym || !e->sym[r.sym]->index)
          eprintf(
              "%s: %s: %s needs the symbol %s, which is to be removed\n",
              argv0,
              e->path,
              s->name,
              r.sym < e->nsym ? e->sym[r.sym]->name : "?"
          );
        r.sym = e->sym[r.sym]->index;
        elf_set_reloc(e, s, k, r);
      }
    } else if (s->type == SHT_GROUP) {
      s->info = s->info < e->nsym ? e->sym[s->info]->index : 0;
    }
  }

  tab->data = data;
  tab->size = (uint64_t)n * entry;
  tab->info = locals;
}

static void
write_groups(struct Elf *e)
{
  for (size_t i = 1; i < e->nsec; ++i) {
    struct ElfSection *s   = e->sec[i];
    size_t             out = 4;

    if (s->drop || s->type != SHT_GROUP)
      continue;
    for (size_t k = 4; k + 4 <= s->size; k += 4) {
      uint64_t member = elf_get(s->data + k, 4);

      if (member < e->nsec && !e->sec[member]->drop) {
        elf_put(s->data + out, 4, e->sec[member]->index);
        out += 4;
      }
    }
    s->size = out;
  }
}

static uint64_t
roundup(uint64_t v, uint64_t to)
{
  return to > 1 ? (v + to - 1) / to * to : v;
}

unsigned char *
elf_pack(struct Elf *e, size_t *packed)
{
  const struct Field *eh = ehfields[e->wide], *sh = shfields[e->wide];
  int                 ehsize = eh[EH_SIZE].at, shent = sh[SH_SIZE].at;
  struct Strings      names = {0}, shnames = {0};
  struct ElfSection  *symnames = NULL, *shstr;
  uint32_t           *nameat;
  unsigned char      *out, *h;
  uint64_t            off, loaded = 0, shoff, size, shnum;

  shnum = number_sections(e);
  write_groups(e);
  if (e->symtab && !e->symtab->drop)
    symnames = e->sec[e->symtab->link];
  write_symbols(e, &names);
  if (symnames) {
    symnames->data = names.data;
    symnames->size = names.len;
  }

  shstr  = elf_section(e, ELF_SHSTRTAB);
  nameat = ecalloc(e->nsec + 1, sizeof(*nameat));
  if (!shstr)
    shstr = symnames;
  if (!shstr) {
    shstr        = elf_add_section(e, ELF_SHSTRTAB, SHT_STRTAB, 0, 0, 1, 0);
    shstr->index = shnum++;
    nameat       = ereallocarray(nameat, e->nsec + 1, sizeof(*nameat));
  }
  intern(&shnames, "");
  for (size_t i = 1; i < e->nsec; ++i)
    if (!e->sec[i]->drop)
      nameat[i] = intern(&shnames, e->sec[i]->name);
  if (shstr == symnames) {
    /* one table for both: the section names follow the symbol names */
    symnames->data = erealloc(symnames->data, symnames->size + shnames.len);
    memcpy(symnames->data + symnames->size, shnames.data, shnames.len);
    for (size_t i = 1; i < e->nsec; ++i)
      nameat[i] += symnames->size;
    symnames->size += shnames.len;
  } else {
    shstr->data = shnames.data;
    shstr->size = shnames.len;
  }

  /* what is loaded stays where it is, the rest follows it */
  for (size_t i = 0; i < e->nseg; ++i)
    if (e->seg[i].filesz && e->seg[i].off + e->seg[i].filesz > loaded)
      loaded = e->seg[i].off + e->seg[i].filesz;
  off = loaded > (uint64_t)ehsize ? loaded : (uint64_t)ehsize;
  for (size_t i = 1; i < e->nsec; ++i) {
    struct ElfSection *s      = e->sec[i];
    int                placed = e->nseg && (s->flags & SHF_ALLOC);

    if (s->drop || placed)
      continue;
    off    = roundup(off, s->align);
    s->off = off;
    if (s->type != SHT_NOBITS)
      off += s->size;
  }
  shoff = roundup(off, e->wide ? 8 : 4);
  size  = shoff + shnum * shent;

  out = ecalloc(1, size);
  if (e->nseg) {
    if (loaded > e->size)
      bad(e->path, "a segment is longer than the file");
    memcpy(out, e->image, loaded);
    /* what was removed from a segment leaves zeros, not its old bytes */
    for (size_t i = 1; i < e->nsec; ++i) {
      const struct ElfSection *s = e->sec[i];

      if (s->drop && s->type != SHT_NOBITS && elf_segment_of(e, s))
        memset(out + s->off, 0, s->size);
    }
  }
  memcpy(out, e->image, ehsize);
  for (size_t i = 1; i < e->nsec; ++i) {
    struct ElfSection *s = e->sec[i];
    unsigned char     *p = out + shoff + (uint64_t)s->index * shent;

    if (s->drop)
      continue;
    if (s->type != SHT_NOBITS && s->size) {
      if (s->off + s->size > shoff)
        bad(e->path, "a loaded section outside every segment");
      memcpy(out + s->off, s->data, s->size);
    }
    put(p, &sh[SH_NAME], nameat[i]);
    put(p, &sh[SH_TYPE], s->type);
    put(p, &sh[SH_FLAGS], s->flags);
    put(p, &sh[SH_ADDR], s->addr);
    put(p, &sh[SH_OFFSET], s->off);
    put(p, &sh[SH_SIZE_], s->size);
    put(p, &sh[SH_LINK], s->link && s->link < e->nsec ? e->sec[s->link]->index : s->link);
    put(p, &sh[SH_INFO], elf_is_reloc(s) && s->info < e->nsec ? e->sec[s->info]->index : s->info);
    put(p, &sh[SH_ALIGN], s->align);
    put(p, &sh[SH_ENTSIZE], s->entsize);
  }
  h = out;
  put(h, &eh[EH_SHOFF], shoff);
  put(h, &eh[EH_SHNUM], shnum);
  put(h, &eh[EH_SHENTSIZE], shent);
  put(h, &eh[EH_SHSTRNDX], shstr->index);
  *packed = size;
  return out;
}

void
elf_write(struct Elf *e, const char *path)
{
  size_t         size;
  unsigned char *out = elf_pack(e, &size);
  struct stat    st;
  FILE          *f;

  /* the mode of what is replaced is kept */
  f = fopen(path, "wb");
  if (!f || fwrite(out, 1, size, f) != size || fclose(f))
    eprintf("%s: %s:", argv0, path);
  if (e->type != ET_REL && stat(path, &st) == 0)
    chmod(path, st.st_mode | ((st.st_mode & 0444) >> 2));
  free(out);
}
