/* reads objects, archives and, for the rest, linker scripts */

#include "inflate.h"
#include "ld.h"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SHT_SYMTAB_SHNDX 18
#define AR_HEADER        60

struct Object         *objects, *internal;
static struct Object **last = &objects;

const char **needed;
size_t       nneeded;

struct Archive {
  const char    *name;
  const uint8_t *mem;
  size_t         size;
  const char    *names; /* the long names */
  size_t         nnames;
  int            thin;
  size_t        *loaded;
  size_t         nloaded, cap;
};

/* a section header in either class */
struct Header {
  uint32_t name, type, link, info;
  uint64_t flags, offset, size, align, entsize;
};

/* names of the comdat groups already taken */
static struct {
  const char **name;
  size_t       n, cap;
} groups;

static int
exists(const char *path)
{
  struct stat st;

  return !stat(path, &st) && !S_ISDIR(st.st_mode);
}

static uint8_t *
read_file(const char *path, size_t *size)
{
  struct stat st;
  uint8_t    *mem;
  size_t      n  = 0;
  int         fd = open(path, O_RDONLY);

  if (fd < 0 || fstat(fd, &st) < 0)
    fatal("cannot open %s:", path);
  *size = st.st_size;
  /* one more so that a script is a string */
  mem = emalloc(*size + 1);
  while (n < *size) {
    ssize_t got = read(fd, mem + n, *size - n);

    if (got <= 0)
      fatal("cannot read %s:", path);
    n += got;
  }
  close(fd);
  mem[n] = '\0';
  return mem;
}

static struct Object *
new_object(const char *name)
{
  struct Object *o = ecalloc(1, sizeof(*o));

  o->name = o->file = name;
  *last             = o;
  last              = &o->next;
  return o;
}

struct InSec *
internal_section(const char *name, uint32_t type, uint64_t flags, uint64_t align)
{
  static struct InSec **end;
  struct InSec         *s = ecalloc(1, sizeof(*s)), **p;

  if (!internal) {
    internal       = ecalloc(1, sizeof(*internal));
    internal->name = internal->file = "linker";
  }
  s->obj   = internal;
  s->name  = name;
  s->type  = type;
  s->flags = flags;
  s->align = align;
  s->rela  = 1;
  s->live  = 1;
  /* its sections are a list through group, the first in internal->sec */
  for (p = end ? end : &internal->sec; *p; p = &(*p)->group)
    ;
  *p  = s;
  end = &s->group;
  return s;
}

static uint64_t
field(const uint8_t *p, int n)
{
  uint64_t v = 0;

  while (n--)
    v = v << 8 | p[n];
  return v;
}

static void
header(const struct Object *o, const uint8_t *p, int wide, struct Header *h)
{
  int w = wide ? 8 : 4;

  if (p < o->mem || p + (wide ? 64 : 40) > o->mem + o->size)
    fatal("%s: a section header is outside the file", o->name);
  h->name    = field(p, 4);
  h->type    = field(p + 4, 4);
  h->flags   = field(p + 8, w);
  h->offset  = field(p + 8 + 2 * w, w);
  h->size    = field(p + 8 + 3 * w, w);
  h->link    = field(p + 8 + 4 * w, 4);
  h->info    = field(p + 12 + 4 * w, 4);
  h->align   = field(p + 16 + 4 * w, w);
  h->entsize = field(p + 16 + 5 * w, w);
}

static const uint8_t *
contents(const struct Object *o, const struct Header *h)
{
  if (h->type == SHT_NOBITS)
    return NULL;
  if (h->offset > o->size || h->size > o->size - h->offset)
    fatal("%s: a section is outside the file", o->name);
  return o->mem + h->offset;
}

static int
group_taken(const char *name)
{
  for (size_t i = 0; i < groups.n; ++i)
    if (!strcmp(groups.name[i], name))
      return 1;
  if (groups.n == groups.cap) {
    groups.cap  = 2 * groups.cap + 64;
    groups.name = ereallocarray(groups.name, groups.cap, sizeof(*groups.name));
  }
  groups.name[groups.n++] = name;
  return 0;
}

static void
read_relocs(struct Object *o, const struct Header *h, int wide, struct InSec *s)
{
  int            rela = h->type == SHT_RELA, w = wide ? 8 : 4;
  size_t         size = (rela ? 3 : 2) * w;
  const uint8_t *p    = contents(o, h);

  s->rela = rela;
  s->nrel = h->size / size;
  s->rel  = ecalloc(s->nrel ? s->nrel : 1, sizeof(*s->rel));
  for (uint32_t i = 0; i < s->nrel; ++i, p += size) {
    struct Rel *r    = &s->rel[i];
    uint64_t    info = field(p + w, w);

    r->offset = field(p, w);
    r->sym    = wide ? info >> 32 : info >> 8;
    r->type   = wide ? (uint32_t)info : info & 0xff;
    if (rela)
      r->addend = wide ? (int64_t)field(p + 2 * w, w) : (int32_t)field(p + 2 * w, w);
    else if (s->data && arch->addend && r->offset < s->size)
      r->addend = arch->addend(s->data + r->offset, r->type);
    if (r->sym >= o->nsym || r->offset > s->size)
      fatal("%s: a relocation of %s is out of range", o->name, s->name);
  }
}

static void
read_symbols(
    struct Object       *o,
    const struct Header *tab,
    const char          *str,
    size_t               nstr,
    const uint8_t       *shndx,
    int                  wide
)
{
  const uint8_t *p    = contents(o, tab);
  size_t         size = wide ? 24 : 16;
  struct Symbol *local;

  o->first_global = tab->info;
  if (o->first_global > o->nsym)
    fatal("%s: bad symbol table", o->name);
  local = ecalloc(o->first_global ? o->first_global : 1, sizeof(*local));
  for (uint32_t i = 0; i < o->nsym; ++i, p += size) {
    uint32_t    name = field(p, 4), sec;
    uint64_t    value, len;
    int         info, other, bind, type;
    const char *s;

    if (wide) {
      info  = p[4];
      other = p[5];
      sec   = field(p + 6, 2);
      value = field(p + 8, 8);
      len   = field(p + 16, 8);
    } else {
      value = field(p + 4, 4);
      len   = field(p + 8, 4);
      info  = p[12];
      other = p[13];
      sec   = field(p + 14, 2);
    }
    bind = info >> 4;
    type = info & 0xf;
    if (name >= nstr)
      fatal("%s: a symbol name is out of range", o->name);
    s = str + name;
    if (sec == SHN_XINDEX && shndx)
      sec = field(shndx + 4 * i, 4);
    else if (sec >= SHN_LORESERVE && sec != SHN_ABS && sec != SHN_COMMON)
      fatal("%s: %s is in a section of a kind that is not known", o->name, s);
    if (sec != SHN_ABS && sec != SHN_COMMON && sec >= o->nsec)
      fatal("%s: %s is in a section that does not exist", o->name, s);

    if (i < o->first_global) {
      struct Symbol *l = &local[i];

      l->name    = s;
      l->obj     = o;
      l->kind    = sec == SHN_UNDEF ? SYM_UNDEF : SYM_DEFINED;
      l->binding = STB_LOCAL;
      l->type    = type;
      l->value   = value;
      l->size    = len;
      if (sec != SHN_UNDEF && sec != SHN_ABS && sec != SHN_COMMON) {
        l->sec = &o->sec[sec];
        if (type == STT_SECTION)
          l->name = l->sec->name;
      }
      o->sym[i] = l;
    } else {
      /* name@@version is the version a plain reference means */
      const char *at = strstr(s, "@@");

      if (at)
        s = estrndup(s, at - s);
      o->sym[i] = symbol_add(o, s, bind, type, other & 3, sec, value, len);
    }
  }
}

/* debug sections may arrive compressed, and are relocated as they really are */
static void
decompress(struct InSec *s, int wide)
{
  size_t        head = wide ? 24 : 12;
  uint64_t      size, align;
  unsigned long out, in;
  uint8_t      *data;

  if (!s->data || s->size < head + 2)
    fatal("%s: %s is too short to be compressed", s->obj->name, s->name);
  if (field(s->data, 4) != ELFCOMPRESS_ZLIB)
    fatal(
        "%s: %s is compressed by a method that is not known, only zlib is", s->obj->name, s->name
    );
  size  = field(s->data + (wide ? 8 : 4), wide ? 8 : 4);
  align = field(s->data + (wide ? 16 : 8), wide ? 8 : 4);
  data  = emalloc(size ? size : 1);
  out   = size;
  /* past the two bytes of the zlib header */
  in = s->size - head - 2;
  if (inflate_raw(data, &out, s->data + head + 2, &in) || out != size)
    fatal("%s: %s does not decompress", s->obj->name, s->name);
  s->data  = data;
  s->size  = size;
  s->align = align ? align : 1;
  s->flags &= ~(uint64_t)SHF_COMPRESSED;
}

/* checks that an elf file is of this link and reads its section headers, NULL
 * if it has none */
static struct Header *
headers(struct Object *o, int *wide, uint32_t *shstrndx)
{
  const uint8_t *m = o->mem;
  struct Header *h, first;
  int            machine;
  uint64_t       shoff;
  uint32_t       shentsize;

  if (o->size < 52 || (m[4] != ELFCLASS32 && m[4] != ELFCLASS64) || m[5] != ELFDATA2LSB)
    fatal("%s: not a little endian elf file", o->name);
  *wide   = m[4] == ELFCLASS64;
  machine = field(m + 18, 2);
  if (!opt.machine)
    opt.machine = machine;
  if (machine != opt.machine)
    fatal("%s: made for another machine", o->name);
  if (!(arch = arch_find(machine)))
    fatal("%s: machine %d is not supported", o->name, machine);
  opt.eflags |= field(m + (*wide ? 48 : 36), 4);

  shoff     = field(m + (*wide ? 40 : 32), *wide ? 8 : 4);
  shentsize = field(m + (*wide ? 58 : 46), 2);
  o->nsec   = field(m + (*wide ? 60 : 48), 2);
  *shstrndx = field(m + (*wide ? 62 : 50), 2);
  if (!shoff)
    return NULL;
  if (shoff > o->size)
    fatal("%s: the section headers are outside the file", o->name);
  header(o, m + shoff, *wide, &first);
  if (!o->nsec)
    o->nsec = first.size;
  if (*shstrndx == SHN_XINDEX)
    *shstrndx = first.link;
  if (*shstrndx >= o->nsec)
    fatal("%s: no section names", o->name);

  h = ecalloc(o->nsec, sizeof(*h));
  for (uint32_t i = 0; i < o->nsec; ++i)
    header(o, m + shoff + (uint64_t)i * shentsize, *wide, &h[i]);
  return h;
}

static void
need(const char *name)
{
  for (size_t i = 0; i < nneeded; ++i)
    if (!strcmp(needed[i], name))
      return;
  needed            = ereallocarray(needed, nneeded + 1, sizeof(*needed));
  needed[nneeded++] = name;
}

/* a shared object is not linked in: it says which names the loader finds in it,
 * and what to ask the loader for. called is that when it names itself nothing */
static void
read_shared(struct Object *o, const char *called)
{
  struct Header *h;
  uint32_t       shstrndx;
  int            wide;

  if (!opt.shared && !opt.pie)
    fatal("%s: a program that uses shared objects is linked with -pie", o->name);
  if (!(h = headers(o, &wide, &shstrndx)))
    fatal("%s: a shared object without sections", o->name);
  for (uint32_t i = 0; i < o->nsec; ++i) {
    const uint8_t *data;
    const char    *str;
    size_t         nstr, ws = wide ? 8 : 4, size = wide ? 24 : 16;

    if (h[i].type != SHT_DYNSYM && h[i].type != SHT_DYNAMIC)
      continue;
    if (h[i].link >= o->nsec)
      fatal("%s: a dynamic table has no names", o->name);
    data = contents(o, &h[i]);
    str  = (const char *)contents(o, &h[h[i].link]);
    nstr = h[h[i].link].size;
    if (h[i].type == SHT_DYNAMIC) {
      for (size_t at = 0; at + 2 * ws <= h[i].size; at += 2 * ws)
        if (field(data + at, ws) == DT_SONAME && field(data + at + ws, ws) < nstr)
          called = str + field(data + at + ws, ws);
      continue;
    }
    for (size_t at = h[i].info * size; at + size <= h[i].size; at += size) {
      const uint8_t *e    = data + at;
      uint32_t       name = field(e, 4), shndx = field(e + (wide ? 6 : 14), 2);
      int            type = e[wide ? 4 : 12] & 15, visibility = e[wide ? 5 : 13] & 3;

      if (name >= nstr)
        continue;
      if (visibility == STV_HIDDEN || visibility == STV_INTERNAL)
        continue;
      /* a program offers what the object leaves to it, and what it defines of
       * its own, which takes the place of the one in the object */
      dynamic_asked(str + name);
      if (shndx != SHN_UNDEF)
        symbol_shared(str + name, type);
    }
  }
  need(called);
  free(h);
}

static void
read_object(struct Object *o)
{
  const uint8_t *m = o->mem;
  struct Header *h;
  int            wide;
  uint32_t       shstrndx, symtab = 0;
  const char    *shstr, *str      = "";
  size_t         nshstr, nstr     = 0;
  const uint8_t *shndx = NULL;

  if (o->size >= 18 && field(m + 16, 2) != ET_REL)
    fatal("%s: only relocatable and shared objects can be linked", o->name);
  if (!(h = headers(o, &wide, &shstrndx)))
    return;
  shstr  = (const char *)contents(o, &h[shstrndx]);
  nshstr = h[shstrndx].size;

  o->sec = ecalloc(o->nsec, sizeof(*o->sec));
  for (uint32_t i = 0; i < o->nsec; ++i) {
    struct InSec *s = &o->sec[i];

    if (h[i].name >= nshstr)
      fatal("%s: a section name is out of range", o->name);
    s->obj     = o;
    s->name    = shstr + h[i].name;
    s->type    = h[i].type;
    s->flags   = h[i].flags;
    s->size    = h[i].size;
    s->align   = h[i].align ? h[i].align : 1;
    s->entsize = h[i].entsize;
    s->link    = h[i].link;
    s->info    = h[i].info;
    s->rela    = 1;
    if (s->align & (s->align - 1))
      fatal("%s: the alignment of %s is not a power of two", o->name, s->name);
    s->data = (uint8_t *)contents(o, &h[i]);
    switch (h[i].type) {
      case SHT_SYMTAB:
        symtab       = i;
        s->discarded = 1;
        break;
      case SHT_SYMTAB_SHNDX:
        shndx        = contents(o, &h[i]);
        s->discarded = 1;
        break;
      case SHT_NULL:
      case SHT_REL:
      case SHT_RELA:
      case SHT_GROUP:
      case SHT_LLVM_ADDRSIG:
        s->discarded = 1;
        break;
      case SHT_STRTAB:
        s->discarded = !(s->flags & SHF_ALLOC);
        break;
    }
    if (!strcmp(s->name, ".note.GNU-stack")) {
      if (s->flags & SHF_EXECINSTR)
        opt.exec_stack = 1;
      s->discarded = 1;
    }
    if ((s->flags & SHF_EXCLUDE) && !opt.relocatable)
      s->discarded = 1;
    if (!(s->flags & SHF_ALLOC) && (opt.strip || opt.strip_debug)
        && (!strncmp(s->name, ".debug", 6) || !strncmp(s->name, ".zdebug", 7)))
      s->discarded = 1;
    s->live = !opt.gc;
    if ((s->flags & SHF_COMPRESSED) && !s->discarded)
      decompress(s, wide);
  }

  if (symtab) {
    const struct Header *t = &h[symtab];

    if (t->link >= o->nsec)
      fatal("%s: the symbol table has no names", o->name);
    str     = (const char *)contents(o, &h[t->link]);
    nstr    = h[t->link].size;
    o->nsym = t->size / (wide ? 24 : 16);
    o->sym  = ecalloc(o->nsym ? o->nsym : 1, sizeof(*o->sym));
  }

  /* groups are decided before the symbols that are in them */
  for (uint32_t i = 0; i < o->nsec; ++i) {
    const uint8_t *g;
    struct InSec **link;
    const uint8_t *entry;
    uint32_t       flags, name, sec;
    const char    *signature;

    if (h[i].type != SHT_GROUP || !symtab || h[i].size < 4)
      continue;
    g     = contents(o, &h[i]);
    flags = field(g, 4);
    if (h[i].info >= o->nsym)
      fatal("%s: a group has no name", o->name);
    entry     = contents(o, &h[symtab]) + (uint64_t)h[i].info * (wide ? 24 : 16);
    name      = field(entry, 4);
    sec       = field(entry + (wide ? 6 : 14), 2);
    signature = name && name < nstr ? str + name : sec < o->nsec ? o->sec[sec].name : "";
    if ((flags & GRP_COMDAT) && group_taken(signature)) {
      for (size_t k = 4; k + 4 <= h[i].size; k += 4)
        if (field(g + k, 4) < o->nsec)
          o->sec[field(g + k, 4)].discarded = 1;
      continue;
    }
    if (!opt.relocatable || opt.force_groups)
      continue;
    link                = &o->sec[i].group;
    o->sec[i].group_sig = h[i].info;
    o->sec[i].discarded = 0;
    for (size_t k = 4; k + 4 <= h[i].size; k += 4)
      if (field(g + k, 4) < o->nsec) {
        *link = &o->sec[field(g + k, 4)];
        link  = &(*link)->group;
      }
  }

  if (symtab)
    read_symbols(o, &h[symtab], str, nstr, shndx, wide);

  for (uint32_t i = 0; i < o->nsec; ++i)
    if (h[i].type == SHT_REL || h[i].type == SHT_RELA) {
      struct InSec *s;

      if (h[i].info >= o->nsec)
        fatal("%s: relocations of no section", o->name);
      s = &o->sec[h[i].info];
      if (!s->discarded)
        read_relocs(o, &h[i], wide, s);
    }
  free(h);
}

static size_t
ar_size(const struct Archive *a, size_t at)
{
  char buf[11];

  if (at + AR_HEADER > a->size)
    fatal("%s: truncated archive", a->name);
  memcpy(buf, a->mem + at + 48, 10);
  buf[10] = '\0';
  return strtoull(buf, NULL, 10);
}

/* the name of the member whose header is at */
static char *
ar_name(const struct Archive *a, size_t at)
{
  const char *h = (const char *)a->mem + at;
  size_t      n;

  if (h[0] == '/' && h[1] >= '0' && h[1] <= '9') {
    size_t off = strtoull(h + 1, NULL, 10);

    for (n = off; n < a->nnames && a->names[n] != '\n'; ++n)
      ;
    if (off >= a->nnames || n == off)
      fatal("%s: bad long name", a->name);
    if (a->names[n - 1] == '/')
      --n;
    return estrndup(a->names + off, n - off);
  }
  for (n = 0; n < 16 && h[n] != '/' && h[n] != ' '; ++n)
    ;
  return estrndup(h, n);
}

void
input_member(struct Archive *a, size_t offset)
{
  struct Object *o;
  char          *name, *full;
  size_t         size;

  for (size_t i = 0; i < a->nloaded; ++i)
    if (a->loaded[i] == offset)
      return;
  if (a->nloaded == a->cap) {
    a->cap    = 2 * a->cap + 32;
    a->loaded = ereallocarray(a->loaded, a->cap, sizeof(*a->loaded));
  }
  a->loaded[a->nloaded++] = offset;

  size = ar_size(a, offset);
  name = ar_name(a, offset);
  full = emalloc(strlen(a->name) + strlen(name) + 3);
  sprintf(full, "%s(%s)", a->name, name);
  o         = new_object(full);
  o->file   = a->name;
  o->member = name;
  if (a->thin) {
    /* the member is a file of its own, named from where the archive is */
    const char *slash = strrchr(a->name, '/');
    char       *path  = emalloc(strlen(a->name) + strlen(name) + 2);

    if (slash && name[0] != '/')
      sprintf(path, "%.*s/%s", (int)(slash - a->name), a->name, name);
    else
      strcpy(path, name);
    o->mem = read_file(path, &o->size);
    free(path);
  } else {
    if (offset + AR_HEADER + size > a->size)
      fatal("%s: truncated archive", a->name);
    o->mem  = a->mem + offset + AR_HEADER;
    o->size = size;
  }
  if (o->size < 4 || memcmp(o->mem, "\177ELF", 4))
    fatal("%s: not an elf file", o->name);
  read_object(o);
}

/* the names a member without an index entry would define */
static void
index_member(struct Archive *a, size_t at)
{
  const uint8_t *m    = a->mem + at + AR_HEADER;
  size_t         size = ar_size(a, at);
  struct Object  o    = {.name = a->name, .mem = m, .size = size};
  struct Header  h, str;
  int            wide;
  uint64_t       shoff;
  uint32_t       shnum, shentsize;

  if (a->thin || size < 52 || at + AR_HEADER + size > a->size || memcmp(m, "\177ELF", 4))
    return;
  wide      = m[4] == ELFCLASS64;
  shoff     = field(m + (wide ? 40 : 32), wide ? 8 : 4);
  shentsize = field(m + (wide ? 58 : 46), 2);
  shnum     = field(m + (wide ? 60 : 48), 2);
  for (uint32_t i = 0; i < shnum; ++i) {
    const uint8_t *p, *names;
    size_t         one = wide ? 24 : 16;

    header(&o, m + shoff + (uint64_t)i * shentsize, wide, &h);
    if (h.type != SHT_SYMTAB)
      continue;
    header(&o, m + shoff + (uint64_t)h.link * shentsize, wide, &str);
    p     = contents(&o, &h);
    names = contents(&o, &str);
    for (size_t k = h.info; k < h.size / one; ++k) {
      const uint8_t *e    = p + k * one;
      uint32_t       name = field(e, 4), sec = field(e + (wide ? 6 : 14), 2);

      if (sec != SHN_UNDEF && sec != SHN_COMMON && name < str.size)
        symbol_lazy((const char *)names + name, a, at);
    }
  }
}

static void
read_archive(const char *path, const uint8_t *mem, size_t size)
{
  struct Archive *a  = ecalloc(1, sizeof(*a));
  size_t          at = 8, index = 0, nindex = 0;
  int             width = 4;

  a->name = path;
  a->mem  = mem;
  a->size = size;
  a->thin = !memcmp(mem, "!<thin>\n", 8);

  /* the index and the long names come first */
  while (at + AR_HEADER <= size) {
    const char *h = (const char *)mem + at;
    size_t      n = ar_size(a, at);

    if (!memcmp(h, "/ ", 2) || !memcmp(h, "/SYM64/ ", 8)) {
      width  = h[1] == ' ' ? 4 : 8;
      index  = at + AR_HEADER;
      nindex = n;
    } else if (!memcmp(h, "// ", 3)) {
      a->names  = h + AR_HEADER;
      a->nnames = n;
    } else {
      break;
    }
    if (at + AR_HEADER + n > size)
      fatal("%s: truncated archive", path);
    at += AR_HEADER + n + (n & 1);
  }

  if (opt.whole_archive) {
    while (at + AR_HEADER <= size) {
      size_t n = ar_size(a, at);

      input_member(a, at);
      at += AR_HEADER + (a->thin ? 0 : n + (n & 1));
    }
  } else if (nindex >= (size_t)width) {
    const uint8_t *p     = mem + index;
    uint64_t       count = 0;
    const char    *name, *end = (const char *)p + nindex;

    for (int i = 0; i < width; ++i)
      count = count << 8 | p[i];
    if (count > nindex / width - 1)
      fatal("%s: bad index", path);
    name = (const char *)p + width * (count + 1);
    for (uint64_t k = 0; k < count && name < end; ++k) {
      uint64_t off = 0;

      for (int i = 0; i < width; ++i)
        off = off << 8 | p[width * (k + 1) + i];
      symbol_lazy(name, a, off);
      name += strlen(name) + 1;
    }
  } else {
    while (at + AR_HEADER <= size) {
      size_t n = ar_size(a, at);

      index_member(a, at);
      at += AR_HEADER + (a->thin ? 0 : n + (n & 1));
    }
  }
}

static void
load(const char *path, const char *called)
{
  size_t   size;
  uint8_t *mem;

  mem = read_file(path, &size);
  if (size >= 8 && (!memcmp(mem, "!<arch>\n", 8) || !memcmp(mem, "!<thin>\n", 8))) {
    read_archive(estrdup(path), mem, size);
  } else if (size >= 4 && !memcmp(mem, "\177ELF", 4)) {
    if (size >= 18 && field(mem + 16, 2) == ET_DYN) {
      struct Object so = {.name = path, .mem = mem, .size = size};

      read_shared(&so, estrdup(called));
    } else {
      struct Object *o = new_object(estrdup(path));

      o->mem  = mem;
      o->size = size;
      read_object(o);
    }
  } else {
    script_parse(estrdup(path), (const char *)mem);
  }
  symbols_resolve();
}

void
input_file(const char *path, int searched)
{
  char *found = NULL;

  /* a script names files that may only be in the library directories */
  if (searched && !exists(path))
    for (size_t i = 0; i < opt.nlibdir; ++i) {
      free(found);
      found = emalloc(strlen(opt.libdir[i]) + strlen(path) + 2);
      sprintf(found, "%s/%s", opt.libdir[i], path);
      if (exists(found)) {
        path = found;
        break;
      }
    }
  load(path, path);
  free(found);
}

/* the file of a library in dir, NULL if it is not there */
static char *
in_dir(const char *dir, const char *form, const char *name)
{
  char *path = emalloc(strlen(dir) + strlen(form) + strlen(name) + 2);

  sprintf(path, "%s/", dir);
  sprintf(path + strlen(path), form, name);
  if (exists(path))
    return path;
  free(path);
  return NULL;
}

void
input_library(const char *name)
{
  char *path = NULL;

  for (size_t i = 0; i < opt.nlibdir && !path; ++i) {
    if (name[0] == ':') {
      path = in_dir(opt.libdir[i], "%s", name + 1);
      continue;
    }
    if ((opt.shared || opt.pie) && !opt.static_libs)
      path = in_dir(opt.libdir[i], "lib%s.so", name);
    if (!path)
      path = in_dir(opt.libdir[i], "lib%s.a", name);
  }
  if (!path)
    fatal("cannot find the library %s", name);
  load(path, strrchr(path, '/') + 1);
  free(path);
}
