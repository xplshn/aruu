/* relocations, and the sections that the linker makes to satisfy them */

#include "script.h"

#include <string.h>

struct Slots {
  struct Symbol **v;
  size_t          n, cap;
  struct InSec   *sec;
};

static struct Slots  got, gottp, tlsgd, tlsdesc, iplt, plt;
static int           tlsld;   /* the got pair of the module itself is made */
static size_t        ntlsrel; /* the relocations of thread locals, after the stored ones */
static struct InSec *igot, *rela_iplt, *rel_dyn;

/* a word of a shared object that holds an address */
struct Stored {
  struct InSec  *in;
  uint64_t       offset;
  struct Symbol *sym;
  int64_t        addend;
  uint32_t       type;
};

static struct Stored *stored;
static size_t         nstored, capstored;

static int
slot(struct Slots *t, struct Symbol *s, uint32_t *at)
{
  if (*at)
    return 0;
  if (t->n == t->cap) {
    t->cap = 2 * t->cap + 16;
    t->v   = ereallocarray(t->v, t->cap, sizeof(*t->v));
  }
  t->v[t->n++] = s;
  *at          = t->n;
  return 1;
}

static struct InSec *
table_section(const char *name, uint64_t flags, uint64_t align)
{
  return internal_section(name, SHT_PROGBITS, SHF_ALLOC | flags, align);
}

static void
need_got(void)
{
  if (!got.sec)
    got.sec = table_section(".got", SHF_WRITE, arch->wordsize);
}

static uint32_t
entry_size(void)
{
  return arch->wordsize == 8 ? 24 : 8;
}

static struct InSec *
reloc_section(const char *name)
{
  struct InSec *s =
      internal_section(name, arch->wordsize == 8 ? SHT_RELA : SHT_REL, SHF_ALLOC, arch->wordsize);

  s->entsize = entry_size();
  return s;
}

static void
store(struct InSec *in, uint64_t offset, struct Symbol *sym, int64_t addend, uint32_t type)
{
  if (!rel_dyn)
    rel_dyn = reloc_section(arch->wordsize == 8 ? ".rela.dyn" : ".rel.dyn");
  if (nstored == capstored) {
    capstored = 2 * capstored + 64;
    stored    = ereallocarray(stored, capstored, sizeof(*stored));
  }
  stored[nstored++] = (struct Stored){in, offset, sym, addend, type};
  rel_dyn->size += entry_size();
}

/* whether only the loader knows where this thread local is */
static int
asked_of_loader(const struct Symbol *sym)
{
  return opt.shared || sym->kind == SYM_SHARED;
}

static void
need_tls_reloc(size_t n)
{
  if (!rel_dyn)
    rel_dyn = reloc_section(arch->wordsize == 8 ? ".rela.dyn" : ".rel.dyn");
  ntlsrel += n;
  rel_dyn->size += n * entry_size();
}

/* the module and the offset in it, which __tls_get_addr takes */
static void
need_pair(int kind, struct Symbol *sym)
{
  need_got();
  if (kind == R_TLSLD) {
    if (tlsld)
      return;
    tlsld = 1;
  } else if (!slot(&tlsgd, sym, &sym->tlsgd)) {
    return;
  }
  got.sec->size += 2 * arch->wordsize;
  /* a program without relaxation knows its own pair and fills it */
  if (asked_of_loader(sym))
    /* the offset in this module is known here, the one in another is not */
    need_tls_reloc(kind == R_TLSGD && bound_at_load(sym) ? 2 : 1);
}

static void
need_gottp(struct Symbol *sym)
{
  need_got();
  if (!slot(&gottp, sym, &sym->gottp))
    return;
  got.sec->size += arch->wordsize;
  if (asked_of_loader(sym))
    need_tls_reloc(1);
}

/* a shared object keeps its descriptors, and a program turns them into T, which
 * the loader puts in a slot if the name is not its own */
static void
need_desc(struct Symbol *sym)
{
  if (!opt.shared) {
    if (bound_at_load(sym))
      need_gottp(sym);
    return;
  }
  need_got();
  if (!slot(&tlsdesc, sym, &sym->tlsdesc))
    return;
  got.sec->size += 2 * arch->wordsize;
  need_tls_reloc(1);
}

/* a shared object holds its thread locals at an offset the program fixes */
int
relocs_static_tls(void)
{
  return opt.shared && gottp.n;
}

static void
need_iplt(struct Symbol *s)
{
  if (!iplt.sec) {
    iplt.sec  = table_section(".iplt", SHF_EXECINSTR, 16);
    igot      = table_section(".igot.plt", SHF_WRITE, arch->wordsize);
    rela_iplt = reloc_section(".rela.iplt");
  }
  if (slot(&iplt, s, &s->iplt)) {
    iplt.sec->size += arch->iplt_size;
    igot->size += arch->wordsize;
    rela_iplt->size += entry_size();
  }
}

/* what keeps a reference to a thread local out of what a loader adjusts */
static const char *
untold(int kind)
{
  switch (kind) {
    case R_TP:
    case R_TP_NEG:
      return "is thread local at a fixed offset, compile with -fPIC";
    case R_GOTTP_ABS:
      return "has its got slot named by address, compile with -fPIC";
    case R_GOTTP_PC:
    case R_GOTTP_LOW:
    case R_GOTTP_PAGE:
    case R_GOTTP_OFF:
    case R_TLSGD:
    case R_TLSLD:
      return arch->tpoff
                 ? NULL
                 : "is thread local, which a shared object is not given on this machine yet";
    default:
      return NULL;
  }
}

/* what keeps a relocation out of a shared object whatever it names, NULL if nothing */
static const char *
unshared(int kind, const struct Symbol *sym)
{
  if (sym->type == STT_GNU_IFUNC)
    return "is an ifunc, which a shared object is not given yet";
  if (kind == R_GOT_ABS)
    return "has its got slot named by address, compile with -fPIC";
  return untold(kind);
}

/* what a shared object names is its own, which moves with it, another one's,
 * which the loader finds by name, or weak and nowhere, which stays */
void
relocs_relative(void)
{
  size_t n = 0;

  for (size_t i = 0; i < nstored; ++i) {
    struct Stored *w    = &stored[i];
    struct Symbol *sym  = w->sym;
    const char    *why  = NULL;
    int            here = sym->kind == SYM_DEFINED;

    /* a script may throw away a section after what it holds was noted */
    if (w->in->discarded)
      continue;
    if (opt.pie && !opt.dynamic) {
      if (here && (sym->script || (sym->sec && !sym->sec->discarded)))
        error(
            "%s: %s is held as an address, which a position independent program does not adjust "
            "yet",
            w->in->obj->name,
            *sym->name ? sym->name : w->in->name
        );
      continue;
    }
    if (!here && sym->kind != SYM_SHARED && sym->binding != STB_WEAK)
      why = "is defined nowhere the loader looks";
    else if (!bound_at_load(sym) && (!here || !(sym->script || (sym->sec && !sym->sec->discarded))))
      continue;
    else if (w->type != arch->absolute[0] && w->type != arch->absolute[1])
      why = "is held in less than a word, compile with -fPIC";
    else if (!(w->in->flags & SHF_WRITE))
      why = "is held in a read only section, compile with -fPIC";
    if (why)
      error("%s: %s %s", w->in->obj->name, *sym->name ? sym->name : w->in->name, why);
    else
      stored[n++] = *w;
  }
  nstored = n;
  if (rel_dyn)
    rel_dyn->size = (n + ntlsrel) * entry_size();
}

struct InSec *
relative_section(void)
{
  return rel_dyn;
}

static void
need_slot(struct Symbol *sym)
{
  need_got();
  if (!slot(&got, sym, &sym->got))
    return;
  got.sec->size += arch->wordsize;
  if (opt.shared || opt.pie)
    store(got.sec, (uint64_t)(sym->got - 1) * arch->wordsize, sym, 0, arch->absolute[0]);
}

/* a call into another shared object goes through a jump by a got slot */
static void
need_stub(struct Symbol *s)
{
  if (!plt.sec)
    plt.sec = table_section(".plt", SHF_EXECINSTR, 16);
  if (slot(&plt, s, &s->stub)) {
    plt.sec->size += arch->iplt_size;
    need_slot(s);
  }
}

void
relocs_scan(void)
{
  if (opt.relocatable || !arch)
    return;
  for (struct Object *o = objects; o; o = o->next)
    for (uint32_t i = 0; i < o->nsec; ++i) {
      struct InSec *s = &o->sec[i];

      if (s->discarded || !s->live || !(s->flags & SHF_ALLOC))
        continue;
      for (uint32_t k = 0; k < s->nrel; ++k) {
        struct Symbol *sym  = o->sym[s->rel[k].sym];
        int            kind = arch->kind(s->rel[k].type);

        if (kind == R_SKIP)
          continue;
        if (kind == R_UNKNOWN) {
          error("%s: relocation type %u in %s is not supported", o->name, s->rel[k].type, s->name);
          continue;
        }
        if (opt.dynamic) {
          const char *why = opt.shared                ? unshared(kind, sym)
                            : sym->kind == SYM_SHARED ? untold(kind)
                                                      : NULL;

          if (why) {
            error("%s: %s %s", o->name, *sym->name ? sym->name : s->name, why);
            continue;
          }
          if (kind == R_ABS)
            store(s, s->rel[k].offset, sym, s->rel[k].addend, s->rel[k].type);
          if (bound_at_load(sym) && (kind == R_PC || kind == R_PAGE_PC || kind == R_GOT_REL)) {
            if (kind != R_PC || sym->type == STT_OBJECT
                || (arch->stub_call && s->rel[k].type != arch->stub_call))
              error(
                  "%s: %s is bound when loaded, and not reached through the got, compile with "
                  "-fPIC",
                  o->name,
                  sym->name
              );
            else
              need_stub(sym);
          }
        }
        if (opt.pie && !opt.dynamic && kind == R_ABS)
          store(s, s->rel[k].offset, sym, s->rel[k].addend, s->rel[k].type);
        /* nothing runs a resolver when a program that may be anywhere starts */
        if (opt.pie && sym->type == STT_GNU_IFUNC) {
          error("%s: %s is not given to a position independent program yet", o->name, sym->name);
          continue;
        }
        if (sym->type == STT_GNU_IFUNC && sym->kind == SYM_DEFINED)
          need_iplt(sym);
        switch (kind) {
          case R_GOT_PC:
          case R_GOT_ABS:
          case R_GOT_LOW:
          case R_GOT_PAGE:
          case R_GOT_OFF:
            need_slot(sym);
            break;
          case R_GOT_REL:
          case R_GOTBASE_PC:
            need_got();
            break;
          case R_GOTTP_PC:
          case R_GOTTP_ABS:
          case R_GOTTP_LOW:
          case R_GOTTP_PAGE:
          case R_GOTTP_OFF:
            need_gottp(sym);
            break;
          case R_TLSDESC_PAGE:
            need_desc(sym);
            break;
          case R_TLSGD:
          case R_TLSLD:
            if (asked_of_loader(sym) || !arch->relax_tls) {
              /* the call that follows is relocated like any other */
              need_pair(kind, sym);
              break;
            }
            /* the call that follows goes with it */
            ++k;
            break;
        }
      }
    }
  /* a plain _GLOBAL_OFFSET_TABLE_ reference needs the table too */
  if (symbol_find("_GLOBAL_OFFSET_TABLE_"))
    need_got();
}

static struct Segment *
tls_segment(void)
{
  for (size_t i = 0; i < nsegment; ++i)
    if (segment[i].type == PT_TLS)
      return &segment[i];
  return NULL;
}

uint64_t
tls_start(void)
{
  struct Segment *s = tls_segment();

  return s ? s->vma : 0;
}

uint64_t
tls_size(void)
{
  struct Segment *s = tls_segment();

  return s ? s->memsz : 0;
}

uint64_t
tls_align(void)
{
  struct Segment *s = tls_segment();

  return s && s->align ? s->align : 1;
}

uint64_t
got_address(void)
{
  return got.sec && got.sec->out ? layout_address(got.sec) : 0;
}

uint64_t
target_address(const struct Symbol *s, int64_t addend)
{
  if (s->iplt)
    return layout_address(iplt.sec) + (uint64_t)(s->iplt - 1) * arch->iplt_size + addend;
  return symbol_address(s, addend);
}

static int64_t
tp(const struct Symbol *s, int64_t addend)
{
  if (s->kind != SYM_DEFINED)
    return 0;
  return arch->tp_offset(symbol_address(s, addend) - tls_start(), tls_size(), tls_align());
}

static uint64_t
got_slot(const struct Symbol *s)
{
  return got_address() + (uint64_t)(s->got - 1) * arch->wordsize;
}

/* the slots of thread offsets follow those of addresses */
static uint64_t
gottp_slot(const struct Symbol *s)
{
  return got_address() + (uint64_t)(got.n + s->gottp - 1) * arch->wordsize;
}

/* the got holds addresses, then thread offsets, then pairs, that of the module last */
static uint64_t
pair_slot(int kind, const struct Symbol *s)
{
  size_t at = got.n + gottp.n + 2 * (kind == R_TLSLD ? tlsgd.n : s->tlsgd - 1);

  return got_address() + (uint64_t)at * arch->wordsize;
}

/* descriptors are pairs after those */
static uint64_t
desc_slot(const struct Symbol *s)
{
  size_t at = got.n + gottp.n + 2 * (tlsgd.n + tlsld + s->tlsdesc - 1);

  return got_address() + (uint64_t)at * arch->wordsize;
}

/* the offset of a thread local in the block of its module */
static uint64_t
dtp(const struct Symbol *s)
{
  return s->kind == SYM_DEFINED ? symbol_address(s, 0) - tls_start() : 0;
}

static uint64_t
stub_address(const struct Symbol *s)
{
  return layout_address(plt.sec) + (uint64_t)(s->stub - 1) * arch->iplt_size;
}

static uint64_t
page(uint64_t v)
{
  return v & ~(uint64_t)0xfff;
}

static uint64_t
value_of(int kind, struct Symbol *s, int64_t a, uint64_t p, int alloc)
{
  switch (kind) {
    case R_ABS:
      /* a short relocation adds what is here to what the loader finds */
      return alloc && s->preemptible ? (uint64_t)a : target_address(s, a);
    case R_PART:
    case R_LOW:
      return target_address(s, a);
    case R_PC:
      return (s->stub ? stub_address(s) + a : target_address(s, a)) - p;
    case R_PAGE_PC:
      return page(target_address(s, a)) - page(p);
    case R_GOT_PC:
      return got_slot(s) + a - p;
    case R_GOT_ABS:
    case R_GOT_LOW:
      return got_slot(s) + a;
    case R_GOT_PAGE:
      return page(got_slot(s) + a) - page(p);
    case R_GOT_OFF:
      return got_slot(s) + a - got_address();
    case R_GOT_REL:
      return target_address(s, a) - got_address();
    case R_GOTBASE_PC:
      return got_address() + a - p;
    case R_TP:
      return tp(s, a);
    case R_TP_NEG:
      return -tp(s, a);
    case R_GOTTP_PC:
      return gottp_slot(s) + a - p;
    case R_GOTTP_ABS:
    case R_GOTTP_LOW:
      return gottp_slot(s) + a;
    case R_GOTTP_PAGE:
      return page(gottp_slot(s) + a) - page(p);
    case R_GOTTP_OFF:
      return gottp_slot(s) + a - got_address();
    case R_DTP:
      /* code of a program got its local dynamic base turned into the thread pointer */
      return alloc && !opt.shared ? (uint64_t)tp(s, a) : symbol_address(s, a) - tls_start();
    case R_TLSGD:
    case R_TLSLD:
      return pair_slot(kind, s) + a - (arch->tls_pc ? p : got_address());
    case R_TLSDESC_PAGE:
      return page(desc_slot(s) + a) - page(p);
    case R_TLSDESC_LOW:
      return desc_slot(s) + a;
    case R_SIZE:
      return s->size + a;
    default:
      return 0;
  }
}

/* the upper part that the low part at a label completes */
static int
upper_part(const struct InSec *s, uint64_t at, uint64_t *v)
{
  for (uint32_t k = 0; k < s->nrel; ++k) {
    const struct Rel *r    = &s->rel[k];
    int               kind = arch->kind(r->type);

    if (r->offset != at
        || (kind != R_PC && kind != R_GOT_PC && kind != R_GOTTP_PC && kind != R_TLSGD))
      continue;
    *v = value_of(kind, s->obj->sym[r->sym], r->addend, layout_address(s) + at, 1);
    return 1;
  }
  return 0;
}

static void
undefined(struct Symbol *s, const struct InSec *in)
{
  if (s->used)
    return;
  s->used = 1;
  error("%s: undefined reference to %s", in->obj->name, s->name);
}

void
relocate_section(struct InSec *s, uint8_t *at)
{
  int alloc = !!(s->flags & SHF_ALLOC);

  for (uint32_t k = 0; k < s->nrel; ++k) {
    const struct Rel *r    = &s->rel[k];
    struct Symbol    *sym  = s->obj->sym[r->sym];
    int               kind = arch->kind(r->type);
    uint64_t          p = layout_address(s) + r->offset, v = 0;
    uint32_t          type = r->type;

    if (kind == R_SKIP || kind == R_UNKNOWN)
      continue;
    if (arch->coded && (s->flags & SHF_EXECINSTR) && r->offset)
      kind = arch->coded(kind, at + r->offset);
    if ((sym->kind == SYM_UNDEF || sym->kind == SYM_LAZY) && sym->binding != STB_WEAK
        && r->sym >= s->obj->first_global) {
      undefined(sym, s);
      continue;
    }
    if (!opt.shared
        && (kind == R_TLSDESC_PAGE || kind == R_TLSDESC_LOW || kind == R_TLSDESC_CALL)) {
      type = arch->relax_desc(at + r->offset, type, !bound_at_load(sym));
      kind = arch->kind(type);
      if (kind == R_SKIP)
        continue;
    }
    if ((kind == R_TLSGD || kind == R_TLSLD) && !asked_of_loader(sym) && arch->relax_tls) {
      int n = k + 1 < s->nrel
                  ? arch->relax_tls(at + r->offset, r->type, s->rel[k + 1].type, tp(sym, 0))
                  : 0;

      if (!n)
        error(
            "%s: %s+0x%llx: a tls sequence that cannot be relaxed",
            s->obj->name,
            s->name,
            (unsigned long long)r->offset
        );
      else
        k += n - 1;
      continue;
    }
    if (kind == R_PCREL_LO) {
      if (!sym->sec || !upper_part(s, symbol_address(sym, 0) - layout_address(s), &v)) {
        error("%s: %s: a low part without its high one", s->obj->name, s->name);
        continue;
      }
    } else if (sym->sec && sym->sec->discarded) {
      /* only what describes the code may point at what was dropped */
      v = 0;
    } else {
      v = value_of(kind, sym, r->addend, p, alloc);
    }
    if (!arch->put(at + r->offset, type, v))
      error(
          "%s: %s+0x%llx: %s is out of reach (relocation type %u, value 0x%llx)",
          s->obj->name,
          s->name,
          (unsigned long long)r->offset,
          sym->name,
          type,
          (unsigned long long)v
      );
  }
}

static void
word(uint8_t *p, uint64_t v)
{
  wr(p, v, arch->wordsize);
}

/* index names a dynamic symbol, 0 none. a short entry has its addend at the
 * place */
static void
reloc_entry(uint8_t *r, uint64_t place, uint64_t index, uint32_t type, uint64_t addend)
{
  unsigned ws = arch->wordsize;

  word(r, place);
  wr(r + ws, index << (ws == 8 ? 32 : 8) | type, ws);
  if (ws == 8)
    wr(r + 16, addend, 8);
}

static void
fill_relative(void)
{
  if (!rel_dyn)
    return;
  rel_dyn->data = ecalloc(nstored + ntlsrel ? nstored + ntlsrel : 1, entry_size());
  for (size_t i = 0; i < nstored; ++i) {
    const struct Stored *w     = &stored[i];
    uint8_t             *at    = rel_dyn->data + i * entry_size();
    uint64_t             place = layout_address(w->in) + w->offset;

    if (bound_at_load(w->sym))
      reloc_entry(at, place, w->sym->dynindex, w->type, w->addend);
    else
      reloc_entry(at, place, 0, arch->relative, target_address(w->sym, w->addend));
  }
}

/* what the loader is to write for thread locals */
static void
fill_tls(void)
{
  uint8_t *r = rel_dyn ? rel_dyn->data + nstored * entry_size() : NULL;

  if (!ntlsrel)
    return;
  for (size_t i = 0; i < gottp.n; ++i) {
    const struct Symbol *s     = gottp.v[i];
    int                  other = bound_at_load(s);

    if (!asked_of_loader(s))
      continue;
    reloc_entry(r, gottp_slot(s), other ? s->dynindex : 0, arch->tpoff, other ? 0 : dtp(s));
    r += entry_size();
  }
  for (size_t i = 0; i < tlsgd.n; ++i) {
    const struct Symbol *s     = tlsgd.v[i];
    int                  other = bound_at_load(s);

    if (!asked_of_loader(s))
      continue;
    reloc_entry(r, pair_slot(R_TLSGD, s), other ? s->dynindex : 0, arch->dtpmod, 0);
    r += entry_size();
    if (other) {
      reloc_entry(r, pair_slot(R_TLSGD, s) + arch->wordsize, s->dynindex, arch->dtpoff, 0);
      r += entry_size();
    }
  }
  if (tlsld) {
    reloc_entry(r, pair_slot(R_TLSLD, NULL), 0, arch->dtpmod, 0);
    r += entry_size();
  }
  for (size_t i = 0; i < tlsdesc.n; ++i) {
    const struct Symbol *s     = tlsdesc.v[i];
    int                  other = bound_at_load(s);

    reloc_entry(r, desc_slot(s), other ? s->dynindex : 0, arch->tlsdesc, other ? 0 : dtp(s));
    r += entry_size();
  }
}

static void
fill_stubs(void)
{
  if (!plt.sec)
    return;
  plt.sec->data = ecalloc(plt.sec->size, 1);
  for (size_t i = 0; i < plt.n; ++i)
    arch->iplt(
        plt.sec->data + i * arch->iplt_size,
        stub_address(plt.v[i]),
        got_slot(plt.v[i]),
        opt.shared || opt.pie ? got_address() : 0
    );
}

void
synthetic_fill(void)
{
  unsigned ws = arch ? arch->wordsize : 8;

  if (got.sec) {
    got.sec->data = ecalloc(got.sec->size ? got.sec->size : 1, 1);
    for (size_t i = 0; i < got.n; ++i)
      /* a short relocation adds what is here to what the loader finds */
      word(got.sec->data + i * ws, bound_at_load(got.v[i]) ? 0 : target_address(got.v[i], 0));
    for (size_t i = 0; i < gottp.n; ++i) {
      const struct Symbol *s = gottp.v[i];

      /* a relocation without an addend of its own finds it here */
      word(
          got.sec->data + (got.n + i) * ws,
          bound_at_load(s)     ? 0
          : asked_of_loader(s) ? dtp(s)
                               : (uint64_t)tp(s, 0)
      );
    }
    for (size_t i = 0; i < tlsgd.n; ++i) {
      const struct Symbol *s    = tlsgd.v[i];
      uint8_t             *pair = got.sec->data + (got.n + gottp.n + 2 * i) * ws;

      if (bound_at_load(s))
        continue;
      /* a program is the first module */
      if (!asked_of_loader(s))
        word(pair, 1);
      word(pair + ws, dtp(s) - arch->dtv_offset);
    }
  }
  fill_relative();
  fill_tls();
  fill_stubs();
  if (!iplt.sec)
    return;
  iplt.sec->data  = ecalloc(iplt.sec->size, 1);
  igot->data      = ecalloc(igot->size, 1);
  rela_iplt->data = ecalloc(rela_iplt->size, 1);
  for (size_t i = 0; i < iplt.n; ++i) {
    uint64_t slot_at  = layout_address(igot) + i * ws;
    uint64_t resolver = symbol_address(iplt.v[i], 0);
    uint8_t *r        = rela_iplt->data + i * entry_size();

    arch->iplt(
        iplt.sec->data + i * arch->iplt_size,
        layout_address(iplt.sec) + i * arch->iplt_size,
        slot_at,
        0
    );
    reloc_entry(r, slot_at, 0, arch->irelative, resolver);
    if (ws != 8)
      word(igot->data + i * ws, resolver);
  }
}

void
allocate_common(void)
{
  if (opt.relocatable)
    return;
  for (struct Symbol *s = symbols; s; s = s->next) {
    struct InSec *in;

    if (s->kind != SYM_COMMON)
      continue;
    in = internal_section("COMMON", SHT_NOBITS, SHF_ALLOC | SHF_WRITE, s->align ? s->align : 1);
    in->size = s->size;
    s->sec   = in;
    s->value = 0;
    s->kind  = SYM_DEFINED;
  }
}

/* one set of constants that are stored once. the first section that holds
 * some of it keeps all of it, in its place */
struct Pool {
  struct InSec *sec, *like; /* the holder, and what it takes in */
  uint8_t      *data;
  uint64_t      size;
  size_t        cap, nslot, n;
  struct Piece *slot; /* from is the offset in the pool plus one, to the length */
  struct Pool  *next;
};

static uint64_t
pool_add(struct Pool *p, const uint8_t *data, size_t len)
{
  uint64_t h = 14695981039346656037ull, at;
  size_t   i;

  for (size_t k = 0; k < len; ++k)
    h = (h ^ data[k]) * 1099511628211ull;
  if (2 * p->n >= p->nslot) {
    size_t        nslot = p->nslot ? 2 * p->nslot : 256;
    struct Piece *slot  = ecalloc(nslot, sizeof(*slot));

    for (size_t k = 0; k < p->nslot; ++k) {
      uint64_t g = 14695981039346656037ull;

      if (!p->slot[k].from)
        continue;
      for (size_t c = 0; c < p->slot[k].to; ++c)
        g = (g ^ p->data[p->slot[k].from - 1 + c]) * 1099511628211ull;
      for (i = g & (nslot - 1); slot[i].from; i = (i + 1) & (nslot - 1))
        ;
      slot[i] = p->slot[k];
    }
    free(p->slot);
    p->slot  = slot;
    p->nslot = nslot;
  }
  for (i = h & (p->nslot - 1); p->slot[i].from; i = (i + 1) & (p->nslot - 1))
    if (p->slot[i].to == len && !memcmp(p->data + p->slot[i].from - 1, data, len))
      return p->slot[i].from - 1;
  at = (p->size + p->like->align - 1) / p->like->align * p->like->align;
  if (at + len > p->cap) {
    p->cap  = 2 * (at + len) + 256;
    p->data = erealloc(p->data, p->cap);
  }
  memset(p->data + p->size, 0, at - p->size);
  memcpy(p->data + at, data, len);
  p->size    = at + len;
  p->slot[i] = (struct Piece){at + 1, len};
  ++p->n;
  return at;
}

/* the length of the piece at data: a string with its end, or one entry */
static size_t
piece_length(const struct InSec *s, size_t off)
{
  size_t e = s->entsize;

  if (!(s->flags & SHF_STRINGS))
    return off + e <= s->size ? e : 0;
  for (size_t at = off; at + e <= s->size; at += e) {
    size_t k = 0;

    while (k < e && !s->data[at + k])
      ++k;
    if (k == e)
      return at + e - off;
  }
  return 0;
}

static void
merge(struct Pool *p, struct InSec *s)
{
  size_t cap = 0;

  /* what is not what it says it is stays as it is */
  for (size_t off = 0, len; off < s->size; off += len)
    if (!(len = piece_length(s, off)))
      return;
  for (size_t off = 0, len; off < s->size; off += len) {
    len = piece_length(s, off);
    if (s->npiece == cap) {
      cap      = 2 * cap + 8;
      s->piece = ereallocarray(s->piece, cap, sizeof(*s->piece));
    }
    s->piece[s->npiece++] = (struct Piece){off, pool_add(p, s->data + off, len)};
  }
  if (s->npiece) {
    if (!p->sec)
      p->sec = s;
    s->merged = p->sec;
  }
}

void
merge_sections(void)
{
  struct Pool *pools = NULL;

  if (opt.relocatable || !opt.merge)
    return;
  for (struct Object *o = objects; o; o = o->next)
    for (uint32_t i = 0; i < o->nsec; ++i) {
      struct InSec *s = &o->sec[i];
      struct Pool  *p;

      if (s->discarded || !s->live || !(s->flags & SHF_MERGE) || !s->entsize || s->nrel || !s->data
          || (s->flags & SHF_WRITE) || !(s->flags & SHF_ALLOC))
        continue;
      for (p = pools; p; p = p->next)
        if (p->like->entsize == s->entsize && p->like->flags == s->flags
            && p->like->align == s->align && !strcmp(p->like->name, s->name))
          break;
      if (!p) {
        p       = ecalloc(1, sizeof(*p));
        p->like = s;
        p->next = pools;
        pools   = p;
      }
      merge(p, s);
    }
  /* only now, as the holder was read like the others */
  for (struct Pool *p = pools; p; p = p->next)
    if (p->sec) {
      p->sec->data = p->data;
      p->sec->size = p->size;
    }
}

static struct {
  struct InSec **v;
  size_t         n, cap;
} reached;

/* the features the processor may assume are those every object was built
 * for, so one without a note has none */
void
merge_properties(void)
{
  uint32_t      want = !arch ? 0 : arch->machine == EM_AARCH64 ? 0xc0000000 : 0xc0000002;
  uint32_t      all = ~0u, seen = 0;
  struct InSec *note;
  uint8_t      *d;
  unsigned      ws;

  if (opt.relocatable || !arch
      || (arch->machine != EM_X86_64 && arch->machine != EM_386 && arch->machine != EM_AARCH64))
    return;
  ws = arch->wordsize;
  for (struct Object *o = objects; o; o = o->next) {
    uint32_t features = 0;

    for (uint32_t i = 0; i < o->nsec; ++i) {
      struct InSec *s = &o->sec[i];

      if (s->discarded || !s->data || strcmp(s->name, ".note.gnu.property"))
        continue;
      s->discarded = 1;
      seen         = 1;
      /* notes of namesz 4, type 5, holding properties of a type and a size */
      for (uint64_t at = 0; at + 16 <= s->size;) {
        uint64_t desc = rd32(s->data + at + 4), p = at + 16, end = p + desc;

        if (end > s->size)
          break;
        while (p + 8 <= end) {
          uint32_t type = rd32(s->data + p), size = rd32(s->data + p + 4);

          if (type == want && size >= 4 && p + 12 <= end)
            features |= rd32(s->data + p + 8);
          p += 8 + (((uint64_t)size + ws - 1) & ~(uint64_t)(ws - 1));
        }
        at = (end + ws - 1) & ~(uint64_t)(ws - 1);
      }
    }
    all &= features;
  }
  if (!seen || !all)
    return;
  d = ecalloc(1, 32);
  wr(d, 4, 4);
  wr(d + 4, ws == 8 ? 16 : 12, 4);
  wr(d + 8, 5, 4);
  memcpy(d + 12, "GNU", 4);
  wr(d + 16, want, 4);
  wr(d + 20, 4, 4);
  wr(d + 24, all, 4);
  note       = internal_section(".note.gnu.property", SHT_NOTE, SHF_ALLOC, ws);
  note->data = d;
  note->size = ws == 8 ? 32 : 28;
}

static void
reach(struct InSec *s)
{
  if (!s || s->live || s->discarded)
    return;
  s->live = 1;
  if (reached.n == reached.cap) {
    reached.cap = 2 * reached.cap + 256;
    reached.v   = ereallocarray(reached.v, reached.cap, sizeof(*reached.v));
  }
  reached.v[reached.n++] = s;
}

static void
reach_symbol(const char *name)
{
  struct Symbol *s = symbol_find(name);

  if (s && s->kind == SYM_DEFINED)
    reach(s->sec);
}

/* __start_x and __stop_x keep every section named x */
static void
reach_named(const char *name)
{
  for (struct Object *o = objects; o; o = o->next)
    for (uint32_t i = 0; i < o->nsec; ++i)
      if (!strcmp(o->sec[i].name, name))
        reach(&o->sec[i]);
}

static void
reach_expression(const struct Expr *e)
{
  if (!e)
    return;
  if (e->op == E_SYM)
    reach_symbol(e->name);
  reach_expression(e->a);
  reach_expression(e->b);
  reach_expression(e->c);
}

void
relocs_gc(void)
{
  if (!opt.gc)
    return;
  layout_keep();
  reach_symbol(opt.entry ? opt.entry : "_start");
  for (struct Symbol *s = symbols; s; s = s->next)
    /* what was asked for by -u or the script */
    if (s->strong_ref && !s->obj && s->kind == SYM_DEFINED)
      reach(s->sec);
  /* what a loader may be asked for by name */
  if (opt.shared || opt.pie)
    for (struct Symbol *s = symbols; s; s = s->next)
      if (dynamic_offers(s))
        reach(s->sec);
  for (struct Stmt *st = script.stmts; st; st = st->next)
    if (st->kind == ST_ASSIGN)
      reach_expression(st->expr);
  for (struct Object *o = objects; o; o = o->next)
    for (uint32_t i = 0; i < o->nsec; ++i) {
      struct InSec *s = &o->sec[i];

      if (s->keep || (s->flags & SHF_GNU_RETAIN) || s->type == SHT_NOTE)
        reach(s);
    }
  while (reached.n) {
    struct InSec *s = reached.v[--reached.n];

    for (uint32_t k = 0; k < s->nrel; ++k) {
      struct Symbol *sym = s->obj->sym[s->rel[k].sym];

      if (sym->sec)
        reach(sym->sec);
      else if (!strncmp(sym->name, "__start_", 8))
        reach_named(sym->name + 8);
      else if (!strncmp(sym->name, "__stop_", 7))
        reach_named(sym->name + 7);
    }
  }
  /* what is not loaded stays, and does not hold anything */
  for (struct Object *o = objects; o; o = o->next)
    for (uint32_t i = 0; i < o->nsec; ++i)
      if (!(o->sec[i].flags & SHF_ALLOC))
        o->sec[i].live = 1;
}
