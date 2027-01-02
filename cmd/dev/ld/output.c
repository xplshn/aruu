/* writes the image: headers, segments, sections, symbols and, for a partial
 * link or --emit-relocs, the relocations */

#include "script.h"
#include "sha1.h"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BUILD_ID_AT 16

struct Buffer {
  uint8_t *v;
  size_t   n, cap;
};

struct Header {
  const char *name;
  uint32_t    type, link, info, name_at;
  uint64_t    flags, addr, offset, size, align, entsize;
};

static struct Buffer  image, symtab, strtab;
static struct Header *headers;
static size_t         nheaders;
static uint32_t       nsyms, first_global, symtab_index;
static int            wide;

/* room for n bytes at offset at, which are zero until written */
static uint8_t *
reserve(struct Buffer *b, size_t at, size_t n)
{
  if (at + n > b->cap) {
    size_t cap = 2 * (at + n) + 4096;

    b->v = erealloc(b->v, cap);
    memset(b->v + b->cap, 0, cap - b->cap);
    b->cap = cap;
  }
  if (at + n > b->n)
    b->n = at + n;
  return b->v + at;
}

static void
append(struct Buffer *b, uint64_t v, int n)
{
  wr(reserve(b, b->n, n), v, n);
}

static uint32_t
string(const char *s)
{
  uint32_t at;

  if (!strtab.n)
    append(&strtab, 0, 1);
  if (!*s)
    return 0;
  at = strtab.n;
  memcpy(reserve(&strtab, at, strlen(s) + 1), s, strlen(s) + 1);
  return at;
}

static uint32_t
symbol_entry(
    const char *name, int bind, int type, int vis, uint32_t shndx, uint64_t value, uint64_t size
)
{
  uint32_t at = string(name);

  append(&symtab, at, 4);
  if (wide) {
    append(&symtab, bind << 4 | type, 1);
    append(&symtab, vis, 1);
    append(&symtab, shndx, 2);
    append(&symtab, value, 8);
    append(&symtab, size, 8);
  } else {
    append(&symtab, value, 4);
    append(&symtab, size, 4);
    append(&symtab, bind << 4 | type, 1);
    append(&symtab, vis, 1);
    append(&symtab, shndx, 2);
  }
  return nsyms++;
}

static int
emitted(const struct OutSec *o)
{
  return o->used || o->has_data || o->size;
}

int
symbol_place(const struct Symbol *s, uint32_t *shndx, uint64_t *value)
{
  if (s->kind == SYM_COMMON) {
    *shndx = SHN_COMMON;
    *value = s->align;
    return 1;
  }
  if (s->kind != SYM_DEFINED) {
    *shndx = SHN_UNDEF;
    *value = 0;
    return 1;
  }
  if (s->sec) {
    const struct InSec *in = s->sec->merged ? s->sec->merged : s->sec;

    if (s->sec->discarded || !s->sec->live || !in->out)
      return 0;
    *shndx = in->out->index;
    *value = symbol_address(s, 0);
    if (s->type == STT_TLS && !opt.relocatable)
      *value -= tls_start();
    return 1;
  }
  *value = s->value;
  *shndx = s->osec && s->osec->index ? s->osec->index : SHN_ABS;
  return 1;
}

static void
add_symbol(struct Symbol *s, int bind)
{
  uint32_t shndx;
  uint64_t value;

  if (!symbol_place(s, &shndx, &value))
    return;
  s->out = symbol_entry(s->name, bind, s->type, s->visibility, shndx, value, s->size);
}

/* globals that nothing outside may see are locals of the result */
static int
made_local(const struct Symbol *s)
{
  return !opt.relocatable && s->kind == SYM_DEFINED
         && (s->visibility == STV_HIDDEN || s->visibility == STV_INTERNAL);
}

static void
build_symbols(void)
{
  int keep_labels = opt.relocatable || opt.emit_relocs;

  symbol_entry("", 0, 0, 0, 0, 0, 0);
  if (keep_labels)
    for (struct OutSec *o = outputs; o; o = o->next)
      if (o->index)
        o->name_at = symbol_entry("", STB_LOCAL, STT_SECTION, 0, o->index, o->vma, 0);
  for (struct Object *o = objects; o; o = o->next)
    for (uint32_t i = 1; i < o->first_global && i < o->nsym; ++i) {
      struct Symbol *s = o->sym[i];

      if (s->type == STT_SECTION || !*s->name || s->kind == SYM_UNDEF
          || (!keep_labels && !opt.discard_none && !strncmp(s->name, ".L", 2)))
        continue;
      add_symbol(s, STB_LOCAL);
    }
  for (struct Symbol *s = symbols; s; s = s->next)
    if (made_local(s))
      add_symbol(s, STB_LOCAL);
  first_global = nsyms;
  for (struct Symbol *s = symbols; s; s = s->next) {
    if (made_local(s) || (!s->ref && s->kind != SYM_DEFINED && s->kind != SYM_COMMON))
      continue;
    if (s->kind == SYM_LAZY && s->binding != STB_WEAK)
      continue;
    add_symbol(s, s->binding);
  }
}

static struct Header *
header(const char *name, uint32_t type)
{
  struct Header *h;

  headers = ereallocarray(headers, nheaders + 1, sizeof(*headers));
  h       = &headers[nheaders++];
  *h      = (struct Header){.name = name, .type = type, .align = 1};
  return h;
}

static void
fill(const struct OutSec *o, uint8_t *at, uint64_t size)
{
  uint8_t pattern[4] = {0};
  int     n          = 1;

  if (o->has_fill) {
    n = 4;
    for (uint32_t v = o->fill; n > 1 && !(v >> (8 * (n - 1))); --n)
      ;
    for (int i = 0; i < n; ++i)
      pattern[i] = o->fill >> (8 * (n - 1 - i));
  } else if ((o->flags & SHF_EXECINSTR) && arch
             && (arch->machine == EM_X86_64 || arch->machine == EM_386)) {
    /* a stray fall through traps, except where pieces run into each other */
    pattern[0] = !strcmp(o->name, ".init") || !strcmp(o->name, ".fini") ? 0x90 : 0xcc;
  } else {
    return;
  }
  for (uint64_t i = 0; i < size; ++i)
    at[i] = pattern[i % n];
}

static void
contents(struct OutSec *o)
{
  uint8_t *at;

  if (o->type == SHT_NOBITS || !o->size)
    return;
  at = reserve(&image, o->offset, o->size);
  fill(o, at, o->size);
  for (struct Stmt *b = o->body; b; b = b->next) {
    if (b->kind == ST_DATA)
      wr(at + b->at, b->value, b->width);
    if (b->kind != ST_INPUT)
      continue;
    for (size_t i = 0; i < b->nin; ++i) {
      struct InSec *s = b->in[i];

      if (s->data)
        memcpy(at + s->offset, s->data, s->size);
      else
        memset(at + s->offset, 0, s->size);
      if (!opt.relocatable && s->nrel)
        relocate_section(s, at + s->offset);
    }
  }
}

/* the output symbol and addend that a relocation of s now refers to */
static uint32_t
output_symbol(struct Symbol *sym, int64_t *addend)
{
  struct InSec *in = sym->sec;

  if (sym->type == STT_SECTION && in) {
    if (in->discarded || !in->out)
      return 0;
    *addend += in->offset;
    return in->out->name_at;
  }
  return sym->out;
}

static void
relocations(struct OutSec *o)
{
  struct Header *h     = NULL;
  struct Buffer  out   = {0};
  int            rela  = 1;
  uint32_t       index = o->index;

  for (struct Stmt *b = o->body; b; b = b->next) {
    if (b->kind != ST_INPUT)
      continue;
    for (size_t i = 0; i < b->nin; ++i) {
      struct InSec *s = b->in[i];

      for (uint32_t k = 0; k < s->nrel; ++k) {
        const struct Rel *r      = &s->rel[k];
        int64_t           addend = r->addend;
        uint32_t          sym    = output_symbol(s->obj->sym[r->sym], &addend);
        uint64_t          at     = o->vma + s->offset + r->offset;

        rela = s->rela;
        append(&out, at, wide ? 8 : 4);
        if (wide)
          append(&out, (uint64_t)sym << 32 | r->type, 8);
        else
          append(&out, sym << 8 | r->type, 4);
        if (rela)
          append(&out, addend, wide ? 8 : 4);
        else if (opt.relocatable && addend != r->addend && o->type != SHT_NOBITS)
          arch->put(image.v + o->offset + s->offset + r->offset, r->type, addend);
      }
    }
  }
  if (!out.n)
    return;
  {
    char *name = emalloc(strlen(o->name) + 6);

    sprintf(name, "%s%s", rela ? ".rela" : ".rel", o->name);
    h = header(name, rela ? SHT_RELA : SHT_REL);
  }
  h->flags   = SHF_INFO_LINK;
  h->info    = index;
  h->align   = wide ? 8 : 4;
  h->entsize = (rela ? 3 : 2) * (wide ? 8 : 4);
  h->size    = out.n;
  h->offset  = (image.n + 7) & ~(size_t)7;
  memcpy(reserve(&image, h->offset, out.n), out.v, out.n);
  free(out.v);
}

/* the members of a group of a partial link, by their new numbers */
static void
group_contents(struct OutSec *o, size_t rela_from)
{
  struct InSec *g;
  struct Buffer out = {0};

  if (!o->body || !o->body->nin)
    return;
  g = o->body->in[0];
  append(&out, GRP_COMDAT, 4);
  for (struct InSec *m = g->group; m; m = m->group) {
    if (!m->out || !m->out->index)
      continue;
    append(&out, m->out->index, 4);
    for (size_t i = rela_from; i < nheaders; ++i)
      if (headers[i].info == m->out->index
          && (headers[i].type == SHT_RELA || headers[i].type == SHT_REL)) {
        append(&out, i, 4);
        headers[i].flags |= SHF_GROUP;
      }
  }
  headers[o->index].offset  = (image.n + 3) & ~(size_t)3;
  headers[o->index].size    = out.n;
  headers[o->index].entsize = 4;
  headers[o->index].align   = 4;
  headers[o->index].link    = symtab_index;
  headers[o->index].info    = g->obj->sym[g->group_sig]->out;
  memcpy(reserve(&image, headers[o->index].offset, out.n), out.v, out.n);
  free(out.v);
}

static void
program_header(uint8_t *p, const struct Segment *s)
{
  wr(p, s->type, 4);
  if (wide) {
    wr(p + 4, s->flags, 4);
    wr(p + 8, s->offset, 8);
    wr(p + 16, s->vma, 8);
    wr(p + 24, s->lma, 8);
    wr(p + 32, s->filesz, 8);
    wr(p + 40, s->memsz, 8);
    wr(p + 48, s->align, 8);
  } else {
    wr(p + 4, s->offset, 4);
    wr(p + 8, s->vma, 4);
    wr(p + 12, s->lma, 4);
    wr(p + 16, s->filesz, 4);
    wr(p + 20, s->memsz, 4);
    wr(p + 24, s->flags, 4);
    wr(p + 28, s->align, 4);
  }
}

static uint64_t
entry_point(void)
{
  const char    *name = opt.entry ? opt.entry : "_start";
  struct Symbol *s    = symbol_find(name);
  char          *end;
  uint64_t       v;

  /* nothing starts a shared object unless it is told what does */
  if (opt.relocatable || (opt.shared && !opt.entry))
    return 0;
  if (s && s->kind == SYM_DEFINED)
    return symbol_address(s, 0);
  v = strtoull(name, &end, 0);
  if (opt.entry && !*end)
    return v;
  for (struct OutSec *o = outputs; o; o = o->next)
    if ((o->flags & SHF_EXECINSTR) && emitted(o)) {
      weprintf("cannot find the entry symbol %s, starting at %s\n", name, o->name);
      return o->vma;
    }
  return 0;
}

static void
file_header(uint64_t shoff, uint32_t shstrndx)
{
  uint8_t *p     = image.v;
  size_t   phnum = opt.relocatable ? 0 : nsegment, ehsize = wide ? 64 : 52;

  memcpy(p, "\177ELF", 4);
  p[4] = wide ? ELFCLASS64 : ELFCLASS32;
  p[5] = ELFDATA2LSB;
  p[6] = EV_CURRENT;
  wr(p + 16, opt.relocatable ? ET_REL : opt.shared || opt.pie ? ET_DYN : ET_EXEC, 2);
  wr(p + 18, opt.machine, 2);
  wr(p + 20, EV_CURRENT, 4);
  if (wide) {
    wr(p + 24, entry_point(), 8);
    wr(p + 32, phnum ? ehsize : 0, 8);
    wr(p + 40, shoff, 8);
    p += 48;
  } else {
    wr(p + 24, entry_point(), 4);
    wr(p + 28, phnum ? ehsize : 0, 4);
    wr(p + 32, shoff, 4);
    p += 36;
  }
  wr(p, opt.eflags, 4);
  wr(p + 4, ehsize, 2);
  wr(p + 6, phnum ? (wide ? 56 : 32) : 0, 2);
  wr(p + 8, phnum, 2);
  wr(p + 10, wide ? 64 : 40, 2);
  wr(p + 12, nheaders, 2);
  wr(p + 14, shstrndx, 2);
}

static uint64_t
section_headers(void)
{
  uint64_t at   = (image.n + 7) & ~(uint64_t)7;
  size_t   size = wide ? 64 : 40;
  int      w    = wide ? 8 : 4;

  reserve(&image, at, nheaders * size);
  for (size_t i = 0; i < nheaders; ++i) {
    const struct Header *h = &headers[i];
    uint8_t             *p = image.v + at + i * size;

    wr(p, h->name_at, 4);
    wr(p + 4, h->type, 4);
    wr(p + 8, h->flags, w);
    wr(p + 8 + w, h->addr, w);
    wr(p + 8 + 2 * w, h->offset, w);
    wr(p + 8 + 3 * w, h->size, w);
    wr(p + 8 + 4 * w, h->link, 4);
    wr(p + 12 + 4 * w, h->info, 4);
    wr(p + 16 + 4 * w, h->align, w);
    wr(p + 16 + 5 * w, h->entsize, w);
  }
  return at;
}

static void
build_id(void)
{
  struct OutSec *found = NULL;
  struct InSec  *note  = NULL;
  struct sha1    hash;
  uint8_t        digest[SHA1_DIGEST_LENGTH];

  for (struct OutSec *o = outputs; o && !found; o = o->next)
    for (struct Stmt *b = o->body; b && !found; b = b->next)
      for (size_t i = 0; b->kind == ST_INPUT && i < b->nin; ++i)
        if (b->in[i]->obj == internal && !strcmp(b->in[i]->name, ".note.gnu.build-id")) {
          found = o;
          note  = b->in[i];
          break;
        }
  if (!found)
    return;
  sha1_init(&hash);
  sha1_update(&hash, image.v, image.n);
  sha1_sum(&hash, digest);
  memcpy(image.v + found->offset + note->offset + BUILD_ID_AT, digest, sizeof(digest));
}

static void
save(void)
{
  struct stat st;
  size_t      done = 0;
  int         fd;

  /* a running program cannot be written to, but it can be replaced */
  if (!stat(opt.output, &st) && S_ISREG(st.st_mode))
    unlink(opt.output);
  fd = open(opt.output, O_WRONLY | O_CREAT | O_TRUNC, opt.relocatable ? 0666 : 0777);
  if (fd < 0)
    fatal("cannot write %s:", opt.output);
  while (done < image.n) {
    ssize_t n = write(fd, image.v + done, image.n - done);

    if (n <= 0)
      fatal("cannot write %s:", opt.output);
    done += n;
  }
  if (close(fd))
    fatal("cannot write %s:", opt.output);
}

void
output_write(void)
{
  struct Header *h;
  size_t         rela_from, shstrtab;
  uint64_t       shoff;
  uint32_t       index = 1;

  wide = !arch || arch->wordsize == 8;
  synthetic_fill();
  reserve(&image, 0, wide ? 64 : 52);

  header("", SHT_NULL)->align = 0;
  for (struct OutSec *o = outputs; o; o = o->next)
    if (emitted(o))
      o->index = index++;
  dynamic_fill();
  for (struct OutSec *o = outputs; o; o = o->next) {
    if (!o->index)
      continue;
    h          = header(o->name, o->type);
    h->flags   = o->flags;
    h->addr    = o->vma;
    h->offset  = o->offset;
    h->size    = o->size;
    h->align   = o->alignment;
    h->entsize = o->entsize;
    h->link    = o->linked ? o->linked->index : 0;
    h->info    = o->info;
  }
  for (struct OutSec *o = outputs; o; o = o->next)
    if (o->index && o->link_order && o->link_order->link < o->link_order->obj->nsec) {
      struct InSec *to = &o->link_order->obj->sec[o->link_order->link];

      if (to->out)
        headers[o->index].link = to->out->index;
    }

  for (struct OutSec *o = outputs; o; o = o->next)
    if (o->index && o->type != SHT_GROUP)
      contents(o);

  build_symbols();
  rela_from = nheaders;
  if (opt.relocatable || opt.emit_relocs)
    for (struct OutSec *o = outputs; o; o = o->next)
      if (o->index && o->type != SHT_GROUP)
        relocations(o);
  symtab_index = opt.strip && !opt.relocatable ? 0 : nheaders;
  for (size_t i = rela_from; i < nheaders; ++i)
    headers[i].link = symtab_index;
  for (struct OutSec *o = outputs; o; o = o->next)
    if (o->index && o->type == SHT_GROUP)
      group_contents(o, rela_from);

  if (symtab_index) {
    h          = header(".symtab", SHT_SYMTAB);
    h->link    = symtab_index + 1;
    h->info    = first_global;
    h->align   = wide ? 8 : 4;
    h->entsize = wide ? 24 : 16;
    h->offset  = (image.n + 7) & ~(size_t)7;
    h->size    = symtab.n;
    memcpy(reserve(&image, h->offset, symtab.n), symtab.v, symtab.n);
    h         = header(".strtab", SHT_STRTAB);
    h->offset = image.n;
    h->size   = strtab.n;
    memcpy(reserve(&image, h->offset, strtab.n), strtab.v, strtab.n);
  }
  shstrtab = nheaders;
  header(".shstrtab", SHT_STRTAB);
  strtab.n                  = 0;
  reserve(&strtab, 0, 1)[0] = '\0';
  for (size_t i = 0; i < nheaders; ++i)
    headers[i].name_at = string(headers[i].name);
  headers[shstrtab].offset = image.n;
  headers[shstrtab].size   = strtab.n;
  memcpy(reserve(&image, image.n, strtab.n), strtab.v, strtab.n);

  if (nheaders >= SHN_LORESERVE)
    fatal("%zu sections are more than an elf header can count", nheaders);
  shoff = section_headers();
  if (!opt.relocatable) {
    size_t   size = wide ? 56 : 32;
    uint8_t *p    = image.v + (wide ? 64 : 52);

    for (size_t i = 0; i < nsegment; ++i) {
      if (segment[i].type == PT_PHDR) {
        segment[i].offset = wide ? 64 : 52;
        segment[i].filesz = segment[i].memsz = nsegment * size;
        for (size_t k = 0; k < nsegment; ++k)
          if (segment[k].type == PT_LOAD && !segment[k].offset) {
            segment[i].vma = segment[k].vma + segment[i].offset;
            segment[i].lma = segment[k].lma + segment[i].offset;
          }
      }
      program_header(p + i * size, &segment[i]);
    }
  }
  file_header(shoff, shstrtab);
  build_id();
  if (!errors)
    save();
}
