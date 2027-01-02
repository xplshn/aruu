/* what a shared object says of itself to what loads it: the symbols it offers
 * and their versions, the tables that find them by name, and the dynamic
 * section that points at all of it, with the names it takes of other shared
 * objects and which ones to load for them */

#include "script.h"

#include <string.h>

struct Export {
  struct Symbol *s;
  uint32_t       name, hash;
  uint16_t       version;
};

/* versions 0 and 1 are what stays inside and what has no version */
enum { VER_LOCAL, VER_GLOBAL, VER_NAMED };

enum { GNU_SHIFT = 26 };

/* what is taken comes first among the symbols, unhashed by DT_GNU_HASH */
static struct Export *exports, *imports;
static size_t         nexports, nimports;
static uint32_t      *needed_names;
static struct InSec  *sysv, *gnu, *dynsym, *dynstr, *versym, *verdef, *dynamic;
static char          *names;
static size_t         nnames;
static uint32_t      *verdef_names;
static uint32_t       nbuckets, nmask, soname_at, rpath_at, nnamed, ws;
static struct InSec  *interp;
/* what the shared objects linked against leave to be defined */
static const char   **asked;
static size_t         nasked;

void
dynamic_asked(const char *name)
{
  asked           = ereallocarray(asked, nasked + 1, sizeof(*asked));
  asked[nasked++] = name;
}

struct InSec *
interp_section(void)
{
  return interp;
}

static int
by_name(const void *a, const void *b)
{
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* what a shared object refers to and does not define is left to the program
 * that loads it, or to what that has loaded */
void
dynamic_leave(void)
{
  for (struct Symbol *s = symbols; s; s = s->next)
    /* the got and the dynamic section are made here, later than this */
    if (s->kind == SYM_UNDEF && s->ref && s->visibility == STV_DEFAULT
        && strcmp(s->name, "_GLOBAL_OFFSET_TABLE_") && strcmp(s->name, "_DYNAMIC"))
      s->kind = SYM_SHARED;
}

static uint32_t
string(const char *s)
{
  size_t   n  = strlen(s) + 1;
  uint32_t at = nnames;

  names = erealloc(names, nnames + n);
  memcpy(names + nnames, s, n);
  nnames += n;
  return at;
}

static uint32_t
sysv_hash(const char *s)
{
  uint32_t h = 0, g;

  for (; *s; ++s) {
    h = (h << 4) + (unsigned char)*s;
    g = h & 0xf0000000;
    h ^= g >> 24;
    h &= ~g;
  }
  return h;
}

static uint32_t
gnu_hash(const char *s)
{
  uint32_t h = 5381;

  for (; *s; ++s)
    h = h * 33 + (unsigned char)*s;
  return h;
}

/* how exact a pattern is: a name beats a pattern, which beats "*" */
static int
exactness(const char *p)
{
  if (!strcmp(p, "*"))
    return 0;
  return strpbrk(p, "*?[") ? 1 : 2;
}

static int
listed(const struct Names *n, const char *name, int exact)
{
  for (size_t i = 0; i < n->n; ++i)
    if (exactness(n->v[i]) == exact && matches(n->v[i], name))
      return 1;
  return 0;
}

static int
in_dynamic_list(const char *name)
{
  for (int exact = 2; exact >= 0; --exact)
    if (listed(&script.dynamic, name, exact))
      return 1;
  return 0;
}

/* a program offers what is asked of it or listed, and no more, so that a name
 * of its own does not take the place of one in a library */
static int
offered(const char *name)
{
  return opt.shared || opt.export_dynamic || in_dynamic_list(name)
         || (nasked && bsearch(&name, asked, nasked, sizeof(*asked), by_name));
}

/* the version the script gives name, or VER_LOCAL when it keeps it in */
static int
version_of(const char *name)
{
  for (int exact = 2; exact >= 0; --exact) {
    int index = VER_NAMED;

    for (size_t i = 0; i < script.nversion; ++i) {
      const struct Version *v = &script.version[i];
      int                   n = v->name ? index++ : VER_GLOBAL;

      if (listed(&v->global, name, exact))
        return n;
      if (listed(&v->local, name, exact))
        return VER_LOCAL;
    }
  }
  return VER_GLOBAL;
}

/* the version under which a definition is offered, VER_LOCAL if it is not */
static int
offered_as(const struct Symbol *s)
{
  if (s->kind != SYM_DEFINED || s->binding == STB_LOCAL || s->visibility == STV_HIDDEN
      || s->visibility == STV_INTERNAL)
    return VER_LOCAL;
  if (!offered(s->name))
    return VER_LOCAL;
  return version_of(s->name);
}

int
dynamic_offers(const struct Symbol *s)
{
  return offered_as(s) != VER_LOCAL;
}

/* a name a shared object offers means the definition of the program, or of an
 * object loaded before, if they have one. -Bsymbolic keeps its own, and a
 * dynamic list keeps all but what it names */
void
dynamic_names(void)
{
  if (nasked)
    qsort(asked, nasked, sizeof(*asked), by_name);
  if (!opt.shared || (opt.bsymbolic && !script.dynamic.n))
    return;
  for (struct Symbol *s = symbols; s; s = s->next)
    s->preemptible = s->visibility == STV_DEFAULT && dynamic_offers(s)
                     && (!script.dynamic.n || in_dynamic_list(s->name));
}

static int
by_bucket(const void *a, const void *b)
{
  const struct Export *x = a, *y = b;
  uint32_t             i = x->hash % nbuckets, j = y->hash % nbuckets;

  if (i != j)
    return i < j ? -1 : 1;
  return strcmp(x->s->name, y->s->name);
}

static void
collect(void)
{
  size_t cap = 0, icap = 0;

  for (struct Symbol *s = symbols; s; s = s->next) {
    int version;

    if (s->kind == SYM_SHARED && s->ref) {
      if (nimports == icap) {
        icap    = 2 * icap + 16;
        imports = ereallocarray(imports, icap, sizeof(*imports));
      }
      imports[nimports].s       = s;
      imports[nimports].version = VER_GLOBAL;
      s->dynindex               = ++nimports;
      continue;
    }

    if ((version = offered_as(s)) == VER_LOCAL || (s->sec && (s->sec->discarded || !s->sec->live)))
      continue;
    if (nexports == cap) {
      cap     = 2 * cap + 16;
      exports = ereallocarray(exports, cap, sizeof(*exports));
    }
    exports[nexports].s       = s;
    exports[nexports].hash    = gnu_hash(s->name);
    exports[nexports].version = version;
    ++nexports;
  }
}

/* the symbols of the table, with the empty one that starts it */
static size_t
count(void)
{
  return 1 + nimports + nexports;
}

/* the one at index i of the table, past the empty one */
static const struct Export *
at_index(size_t i)
{
  return i <= nimports ? &imports[i - 1] : &exports[i - 1 - nimports];
}

static struct InSec *
table(const char *name, uint32_t type, uint64_t flags, uint64_t align, uint64_t size,
      uint32_t entsize)
{
  struct InSec *s = internal_section(name, type, SHF_ALLOC | flags, align);

  s->size    = size;
  s->entsize = entsize;
  s->data    = ecalloc(size ? size : 1, 1);
  return s;
}

static size_t
entries(void)
{
  /* soname, flags, symtab, syment, strtab, strsz and the end */
  size_t n = 7;

  if (!opt.soname)
    --n;
  if (!(opt.bsymbolic && !script.dynamic.n) && !relocs_static_tls())
    --n;
  n += !!sysv + !!gnu;
  /* the table of what moves, its size and that of an entry. ends if it has none */
  n += 3 + nneeded;
  /* the tags of what runs before and after, of a program and of where libraries
   * are searched. what is left of these ends the table */
  n += 11;
  if (nnamed)
    n += 3;
  return n;
}

void
dynamic_prepare(void)
{
  struct Symbol *d;
  size_t         defs = 0, size;

  ws = arch->wordsize;
  if (opt.interp && !opt.shared) {
    size_t n = strlen(opt.interp) + 1;

    interp       = table(".interp", SHT_PROGBITS, 0, 1, n, 0);
    memcpy(interp->data, opt.interp, n);
  }
  collect();
  nbuckets = nexports / 4 + 1;
  if (nexports)
    qsort(exports, nexports, sizeof(*exports), by_bucket);
  for (size_t i = 0; i < nexports; ++i)
    exports[i].s->dynindex = 1 + nimports + i;
  string("");
  if (opt.soname)
    soname_at = string(opt.soname);
  if (opt.rpath)
    rpath_at = string(opt.rpath);
  needed_names = ereallocarray(NULL, nneeded ? nneeded : 1, sizeof(*needed_names));
  for (size_t i = 0; i < nneeded; ++i)
    needed_names[i] = string(needed[i]);
  for (size_t i = 0; i < nimports; ++i)
    imports[i].name = string(imports[i].s->name);
  for (size_t i = 0; i < nexports; ++i)
    exports[i].name = string(exports[i].s->name);
  for (size_t i = 0; i < script.nversion; ++i)
    nnamed += !!script.version[i].name;
  if (nnamed) {
    const char *base = strrchr(opt.output, '/');

    verdef_names    = ereallocarray(NULL, nnamed + 1, sizeof(*verdef_names));
    verdef_names[0] = opt.soname ? soname_at : string(base ? base + 1 : opt.output);
    for (size_t i = 0; i < script.nversion; ++i)
      if (script.version[i].name)
        verdef_names[++defs] = string(script.version[i].name);
  }

  if (opt.hash_style & HASH_SYSV)
    sysv = table(".hash", SHT_HASH, 0, 4, (2 + 2 * count()) * 4, 4);
  if (opt.hash_style & HASH_GNU) {
    /* a dozen bits of the filter for each symbol, in a power of two words */
    for (nmask = 1; nmask * ws * 8 < nexports * 12; nmask *= 2)
      ;
    gnu = table(".gnu.hash", SHT_GNU_HASH, 0, ws, 16 + nmask * ws + (nbuckets + nexports) * 4, 0);
  }
  dynsym = table(".dynsym", SHT_DYNSYM, 0, ws, count() * (ws == 8 ? 24 : 16),
                 ws == 8 ? 24 : 16);
  dynstr = table(".dynstr", SHT_STRTAB, 0, 1, nnames, 0);
  memcpy(dynstr->data, names, nnames);
  if (nnamed) {
    versym = table(".gnu.version", SHT_GNU_VERSYM, 0, 2, count() * 2, 2);
    /* an entry and its name each, and a second name for one with a parent */
    size = 28 * (nnamed + 1);
    for (size_t i = 0; i < script.nversion; ++i)
      size += script.version[i].name && script.version[i].parent ? 8 : 0;
    verdef = table(".gnu.version_d", SHT_GNU_VERDEF, 0, 4, size, 0);
  }
  dynamic = table(".dynamic", SHT_DYNAMIC, SHF_WRITE, ws, entries() * 2 * ws, 2 * ws);

  d             = symbol_get("_DYNAMIC");
  d->kind       = SYM_DEFINED;
  d->binding    = STB_GLOBAL;
  d->visibility = STV_HIDDEN;
  d->type       = STT_OBJECT;
  d->obj        = internal;
  d->sec        = dynamic;
  d->value      = 0;
}

struct InSec *
dynamic_section(void)
{
  return dynamic;
}

static void
fill_symbols(void)
{
  uint8_t *p = dynsym->data;

  for (size_t i = 1; i < count(); ++i) {
    struct Symbol *s     = at_index(i)->s;
    uint32_t       shndx = SHN_UNDEF;
    uint64_t       value = 0;

    p += dynsym->entsize;
    symbol_place(s, &shndx, &value);
    wr(p, at_index(i)->name, 4);
    if (ws == 8) {
      p[4] = s->binding << 4 | s->type;
      p[5] = s->visibility;
      wr(p + 6, shndx, 2);
      wr(p + 8, value, 8);
      wr(p + 16, s->size, 8);
    } else {
      wr(p + 4, value, 4);
      wr(p + 8, s->size, 4);
      p[12] = s->binding << 4 | s->type;
      p[13] = s->visibility;
      wr(p + 14, shndx, 2);
    }
  }
}

static void
fill_sysv(void)
{
  uint32_t n       = count();
  uint8_t *buckets = sysv->data + 8, *chains = buckets + 4 * n;

  wr(sysv->data, n, 4);
  wr(sysv->data + 4, n, 4);
  for (uint32_t i = 1; i < n; ++i) {
    uint8_t *b = buckets + 4 * (sysv_hash(at_index(i)->s->name) % n);

    /* the new one goes in front of the chain */
    memcpy(chains + 4 * i, b, 4);
    wr(b, i, 4);
  }
}

static void
fill_gnu(void)
{
  uint8_t  *filter  = gnu->data + 16, *buckets = filter + nmask * ws,
           *chains  = buckets + 4 * nbuckets;
  uint64_t *words   = ecalloc(nmask, sizeof(*words));
  uint32_t  bits    = ws * 8;

  wr(gnu->data, nbuckets, 4);
  wr(gnu->data + 4, 1 + nimports, 4); /* the first symbol that is found by name */
  wr(gnu->data + 8, nmask, 4);
  wr(gnu->data + 12, GNU_SHIFT, 4);
  for (size_t i = 0; i < nexports; ++i) {
    uint32_t h = exports[i].hash, b = h % nbuckets;
    int      first = !i || exports[i - 1].hash % nbuckets != b;
    int      last  = i + 1 == nexports || exports[i + 1].hash % nbuckets != b;

    words[h / bits % nmask] |= (uint64_t)1 << h % bits | (uint64_t)1 << (h >> GNU_SHIFT) % bits;
    if (first)
      wr(buckets + 4 * b, 1 + nimports + i, 4);
    wr(chains + 4 * i, (h & ~(uint32_t)1) | last, 4);
  }
  for (uint32_t i = 0; i < nmask; ++i)
    wr(filter + i * ws, words[i], ws);
  free(words);
}

static void
fill_versions(void)
{
  uint8_t *p     = verdef->data;
  size_t   index = 0;

  for (size_t i = 1; i < count(); ++i)
    wr(versym->data + 2 * i, at_index(i)->version, 2);
  for (size_t i = 0; i <= script.nversion; ++i) {
    /* the first names the file, the rest what the script does */
    const struct Version *v      = i ? &script.version[i - 1] : NULL;
    const char           *name   = v ? v->name : names + verdef_names[0];
    uint32_t              parent = 0, count = 1, size;

    if (v && !v->name)
      continue;
    if (v && v->parent) {
      for (size_t k = 0, n = 0; k < script.nversion; ++k)
        if (script.version[k].name) {
          ++n;
          if (!strcmp(script.version[k].name, v->parent))
            parent = verdef_names[n];
        }
      if (!parent)
        fatal("version %s follows %s, which is not one", v->name, v->parent);
      count = 2;
    }
    size = 20 + 8 * count;
    wr(p, 1, 2);
    wr(p + 2, !v, 2); /* the base */
    wr(p + 4, index + 1, 2);
    wr(p + 6, count, 2);
    wr(p + 8, sysv_hash(name), 4);
    wr(p + 12, 20, 4);
    wr(p + 16, index < nnamed ? size : 0, 4);
    wr(p + 20, verdef_names[index], 4);
    wr(p + 24, count > 1 ? 8 : 0, 4);
    if (count > 1)
      wr(p + 28, parent, 4);
    p += size;
    ++index;
  }
}

static void
entry(uint8_t **p, uint64_t tag, uint64_t value)
{
  wr(*p, tag, ws);
  wr(*p + ws, value, ws);
  *p += 2 * ws;
}

static void
link_to(struct InSec *s, struct InSec *to, uint32_t info)
{
  if (s && s->out) {
    s->out->linked = to->out;
    s->out->info   = info;
  }
}

/* what the loader runs before and after the program or the object */
static void
fill_hooks(uint8_t **p)
{
  static const struct {
    const char *name;
    uint64_t    at, size;
  } arrays[] = {
      {".preinit_array", DT_PREINIT_ARRAY, DT_PREINIT_ARRAYSZ},
      {".init_array", DT_INIT_ARRAY, DT_INIT_ARRAYSZ},
      {".fini_array", DT_FINI_ARRAY, DT_FINI_ARRAYSZ},
  };
  static const struct {
    const char *name;
    uint64_t    at;
  } calls[] = {{"_init", DT_INIT}, {"_fini", DT_FINI}};

  for (size_t i = 0; i < sizeof(arrays) / sizeof(arrays[0]); ++i) {
    const struct OutSec *o = output_named(arrays[i].name);

    /* a shared object runs nothing ahead of those it needs */
    if (!o || !o->size || (opt.shared && arrays[i].at == DT_PREINIT_ARRAY))
      continue;
    entry(p, arrays[i].at, o->vma);
    entry(p, arrays[i].size, o->size);
  }
  for (size_t i = 0; i < sizeof(calls) / sizeof(calls[0]); ++i) {
    const struct Symbol *s = symbol_find(calls[i].name);

    if (s && s->kind == SYM_DEFINED)
      entry(p, calls[i].at, symbol_address(s, 0));
  }
}

/* once every section has its place and index */
void
dynamic_fill(void)
{
  struct InSec *rel;
  uint8_t      *p;
  uint32_t      flags;

  if (!dynamic)
    return;
  fill_symbols();
  if (sysv)
    fill_sysv();
  if (gnu)
    fill_gnu();
  if (versym)
    fill_versions();

  p = dynamic->data;
  for (size_t i = 0; i < nneeded; ++i)
    entry(&p, DT_NEEDED, needed_names[i]);
  if (opt.soname)
    entry(&p, DT_SONAME, soname_at);
  if (opt.rpath)
    entry(&p, DT_RUNPATH, rpath_at);
  /* it would make the loader look here first, past what a dynamic list leaves open */
  flags = (opt.bsymbolic && !script.dynamic.n ? DF_SYMBOLIC : 0)
          | (relocs_static_tls() ? DF_STATIC_TLS : 0);
  if (flags)
    entry(&p, DT_FLAGS, flags);
  entry(&p, DT_SYMTAB, layout_address(dynsym));
  entry(&p, DT_SYMENT, dynsym->entsize);
  entry(&p, DT_STRTAB, layout_address(dynstr));
  entry(&p, DT_STRSZ, nnames);
  /* one with no entries is not named: a kernel takes its vdso to hold none */
  if ((rel = relative_section()) && rel->size) {
    entry(&p, ws == 8 ? DT_RELA : DT_REL, layout_address(rel));
    entry(&p, ws == 8 ? DT_RELASZ : DT_RELSZ, rel->size);
    entry(&p, ws == 8 ? DT_RELAENT : DT_RELENT, rel->entsize);
  }
  if (gnu)
    entry(&p, DT_GNU_HASH, layout_address(gnu));
  if (sysv)
    entry(&p, DT_HASH, layout_address(sysv));
  if (nnamed) {
    entry(&p, DT_VERSYM, layout_address(versym));
    entry(&p, DT_VERDEF, layout_address(verdef));
    entry(&p, DT_VERDEFNUM, nnamed + 1);
  }
  fill_hooks(&p);
  if (!opt.shared) {
    /* where a debugger finds what the loader has loaded */
    entry(&p, DT_DEBUG, 0);
    entry(&p, DT_FLAGS_1, DF_1_PIE);
  }
  entry(&p, DT_NULL, 0);

  link_to(dynsym, dynstr, 1);
  link_to(relative_section(), dynsym, 0);
  link_to(dynamic, dynstr, 0);
  link_to(sysv, dynsym, 0);
  link_to(gnu, dynsym, 0);
  link_to(versym, dynsym, 0);
  link_to(verdef, dynstr, nnamed + 1);
}
