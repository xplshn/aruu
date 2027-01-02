/* see LICENSE file for copyright and license details */

/* an elf file written again with sections and symbols removed or changed, or
 * the bytes it loads alone. an archive has each of its objects written again.
 * options mean what they do to the other objcopy and to llvm objcopy, and only
 * those the builds here give are taken */

#include "../ar/archive.h"
#include "../obj/elfobj.h"
#include "../strs.h"
#include "util.h"

#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the names an option was given, patterns when -w says so */
struct Names {
  char **v;
  size_t n;
};

struct Pair {
  char *from, *to;
};

struct Pairs {
  struct Pair *v;
  size_t       n;
};

static struct {
  struct Names only, remove, strip, strip_unneeded, keep_global;
  struct Pairs redefine, setflags, dump;
  const char  *prefix;
  int          wildcard, strip_all, strip_debug, binary;
} opt;

/* what an option does with its value */
enum { FLAG, NAME, PAIR, TEXT, FORMAT };

static const struct Option {
  const char *letter, *name; /* either may be null */
  int         kind;
  void       *to;
} options[] = {
    {"-S", "--strip-all", FLAG, &opt.strip_all},
    {"-g", "--strip-debug", FLAG, &opt.strip_debug},
    {"-w", "--wildcard", FLAG, &opt.wildcard},
    {"-O", NULL, FORMAT, &opt.binary},
    {"-j", "--only-section", NAME, &opt.only},
    {"-R", "--remove-section", NAME, &opt.remove},
    {"-N", "--strip-symbol", NAME, &opt.strip},
    {"-G", "--keep-global-symbol", NAME, &opt.keep_global},
    {NULL, "--strip-unneeded-symbol", NAME, &opt.strip_unneeded},
    {NULL, "--redefine-sym", PAIR, &opt.redefine},
    {NULL, "--set-section-flags", PAIR, &opt.setflags},
    {NULL, "--dump-section", PAIR, &opt.dump},
    {NULL, "--prefix-symbols", TEXT, &opt.prefix},
};

/* the words for the flags of a section, and what each does to them */
static const struct SectionFlag {
  const char *word;
  uint64_t    set, clear;
  int         contents; /* the section has bytes in the file */
} sectionflags[] = {
    {"alloc", SHF_ALLOC, 0, 0},     {"readonly", 0, SHF_WRITE, 0}, {"code", SHF_EXECINSTR, 0, 0},
    {"merge", SHF_MERGE, 0, 0},     {"strings", SHF_STRINGS, 0, 0}, {"exclude", SHF_EXCLUDE, 0, 0},
    {"contents", 0, 0, 1},          {"load", 0, 0, 1},       {"noload", 0, 0, 1},
};

/* sections that hold what only a debugger reads, and those that stripping
 * keeps although nothing loads them, by how their names begin */
static const char *const debugging[] = {".debug", ".zdebug", ".stab", ".gdb_index"};
static const char *const kept[]      = {".gnu.warning"};

static void
usage(void)
{
  eprintf("usage: %s [-gSw] [-O binary] [-j section] [-R section] [-N symbol] [-G symbol]\n"
          "       [--prefix-symbols=prefix] [--redefine-sym old=new]\n"
          "       [--set-section-flags section=flags] [--strip-unneeded-symbol=symbol]\n"
          "       [--dump-section section=file]\n"
          "       input [output]\n",
          argv0);
}

static void
add(struct Names *names, const char *name)
{
  names->v             = ereallocarray(names->v, names->n + 1, sizeof(*names->v));
  names->v[names->n++] = estrdup(name);
}

static int
has(const struct Names *names, const char *name)
{
  for (size_t i = 0; i < names->n; ++i)
    if (opt.wildcard ? fnmatch(names->v[i], name, 0) == 0 : strcmp(names->v[i], name) == 0)
      return 1;
  return 0;
}

static int
begins(const char *s, const char *const *with, size_t n)
{
  for (size_t i = 0; i < n; ++i)
    if (hasprefix(s, with[i]))
      return 1;
  return 0;
}

static void
pair(struct Pairs *p, const char *arg)
{
  char *from = estrdup(arg), *eq = strchr(from, '=');

  if (!eq)
    usage();
  *eq          = 0;
  p->v         = ereallocarray(p->v, p->n + 1, sizeof(*p->v));
  p->v[p->n++] = (struct Pair){from, eq + 1};
}

/* the value of the option at argv[*i] spelled so: after =, against a letter,
 * or in the next word. null when argv[*i] is another */
static const char *
value(char **argv, int *i, const char *option)
{
  size_t n;

  if (!option || !hasprefix(argv[*i], option))
    return NULL;
  n = strlen(option);
  if (argv[*i][n] == '=')
    return argv[*i] + n + 1;
  if (argv[*i][n])
    return option[1] != '-' ? argv[*i] + n : NULL;
  if (!argv[*i + 1])
    usage();
  return argv[++*i];
}

static void
take(const struct Option *o, const char *v)
{
  switch (o->kind) {
    case NAME:
      add(o->to, v);
      break;
    case PAIR:
      pair(o->to, v);
      break;
    case TEXT:
      *(const char **)o->to = v;
      break;
    case FORMAT:
      if (strcmp(v, "binary"))
        eprintf("%s: the only output format is binary, or that of the input\n", argv0);
      *(int *)o->to = 1;
      break;
  }
}

static void
option(char **argv, int *i)
{
  for (size_t k = 0; k < LEN(options); ++k) {
    const struct Option *o = &options[k];
    const char          *v;

    if (o->kind == FLAG) {
      if ((o->letter && strcmp(argv[*i], o->letter) == 0)
          || (o->name && strcmp(argv[*i], o->name) == 0)) {
        *(int *)o->to = 1;
        return;
      }
    } else if ((v = value(argv, i, o->letter)) || (v = value(argv, i, o->name))) {
      take(o, v);
      return;
    }
  }
  usage();
}

/* the flags a section has after being told a list of the words for them */
static void
set_flags(struct ElfSection *s, const char *list)
{
  uint64_t flags = SHF_WRITE, said = SHF_WRITE;
  int      contents = 0;
  char    *copy = estrdup(list);

  for (size_t i = 0; i < LEN(sectionflags); ++i)
    said |= sectionflags[i].set;
  for (char *word = strtok(copy, ","); word; word = strtok(NULL, ",")) {
    size_t i = 0;

    while (i < LEN(sectionflags) && strcmp(word, sectionflags[i].word))
      ++i;
    if (i == LEN(sectionflags))
      eprintf("unknown section flag %s\n", word);
    flags = (flags | sectionflags[i].set) & ~sectionflags[i].clear;
    contents |= sectionflags[i].contents;
  }
  free(copy);
  s->flags = (s->flags & ~said) | flags;
  if (contents && s->type == SHT_NOBITS) {
    s->type = SHT_PROGBITS;
    s->data = ecalloc(1, s->size ? s->size : 1);
  }
}

static void
sections(struct Elf *e)
{
  struct ElfSection *names = elf_section(e, ELF_SHSTRTAB);

  for (size_t i = 1; i < e->nsec; ++i) {
    struct ElfSection *s = e->sec[i];

    for (size_t k = 0; k < opt.setflags.n; ++k)
      if (strcmp(s->name, opt.setflags.v[k].from) == 0)
        set_flags(s, opt.setflags.v[k].to);
    if (has(&opt.remove, s->name))
      s->drop = 1;
    if (opt.strip_debug && begins(s->name, debugging, LEN(debugging)))
      s->drop = 1;
    /* what nothing loads goes, but the names of the sections that stay */
    if (opt.strip_all && !(s->flags & SHF_ALLOC) && s != names && !elf_segment_of(e, s)
        && !begins(s->name, kept, LEN(kept)))
      s->drop = 1;
  }
}

static void
symbols(struct Elf *e)
{
  unsigned char *used = ecalloc(e->nsym ? e->nsym : 1, 1);

  for (size_t i = 1; i < e->nsec; ++i) {
    const struct ElfSection *s = e->sec[i];

    if (s->drop || !elf_is_reloc(s) || !e->symtab || e->sec[s->link] != e->symtab)
      continue;
    for (size_t k = 0; k < elf_nrelocs(e, s); ++k) {
      struct ElfReloc r = elf_reloc(e, s, k);

      if (r.sym < e->nsym)
        used[r.sym] = 1;
    }
  }
  for (size_t i = 1; i < e->nsym; ++i) {
    struct ElfSymbol *s = e->sym[i];

    if (has(&opt.strip, s->name) || (opt.strip_debug && s->type == STT_FILE))
      s->drop = 1;
    /* in what will not be linked again nothing needs a name */
    if (has(&opt.strip_unneeded, s->name)
        && (e->type != ET_REL
            || (!used[i] && s->type != STT_SECTION
                && (s->bind == STB_LOCAL || elf_undefined(s)))))
      s->drop = 1;
    if (opt.keep_global.n && s->bind != STB_LOCAL && !elf_undefined(s)
        && !has(&opt.keep_global, s->name))
      s->bind = STB_LOCAL;
    for (size_t k = 0; k < opt.redefine.n; ++k)
      if (strcmp(s->name, opt.redefine.v[k].from) == 0) {
        s->name = opt.redefine.v[k].to;
        break;
      }
    if (opt.prefix && s->type != STT_SECTION) {
      size_t n    = strlen(opt.prefix) + strlen(s->name) + 1;
      char  *name = emalloc(n);

      snprintf(name, n, "%s%s", opt.prefix, s->name);
      s->name = name;
    }
  }
  free(used);
}

/* the bytes each section named to --dump-section has, in its file */
static void
dump(const struct Elf *e)
{
  for (size_t k = 0; k < opt.dump.n; ++k) {
    const struct ElfSection *s = NULL;
    const char              *path = opt.dump.v[k].to;
    FILE                    *f;

    for (size_t i = 1; !s && i < e->nsec; ++i)
      if (strcmp(e->sec[i]->name, opt.dump.v[k].from) == 0)
        s = e->sec[i];
    if (!s || s->type == SHT_NOBITS)
      eprintf("%s: no bytes of a section %s to dump\n", argv0, opt.dump.v[k].from);
    f = fopen(path, "wb");
    if (!f)
      eprintf("%s: %s:", argv0, path);
    fwrite(s->data, 1, s->size, f);
    efshut(f, path);
  }
}

struct Piece {
  uint64_t                 at;
  const struct ElfSection *s;
};

static int
byload(const void *a, const void *b)
{
  const struct Piece *x = a, *y = b;

  return (x->at > y->at) - (x->at < y->at);
}

/* where a section is loaded, which a segment may put apart from where it
 * runs */
static uint64_t
load_address(const struct Elf *e, const struct ElfSection *s)
{
  const struct ElfSegment *g = elf_segment_of(e, s);

  return g && g->type == PT_LOAD ? g->paddr + (s->off - g->off) : s->addr;
}

static void
write_binary(struct Elf *e, const char *path)
{
  struct Piece *v = ereallocarray(NULL, e->nsec ? e->nsec : 1, sizeof(*v));
  size_t        n = 0;
  uint64_t      end = 0;
  FILE         *f;

  for (size_t i = 1; i < e->nsec; ++i) {
    const struct ElfSection *s = e->sec[i];

    if (s->drop || s->type == SHT_NOBITS || !s->size)
      continue;
    if (!(s->flags & SHF_ALLOC) || (opt.only.n && !has(&opt.only, s->name)))
      continue;
    v[n].s    = s;
    v[n++].at = load_address(e, s);
  }
  qsort(v, n, sizeof(*v), byload);

  f = fopen(path, "wb");
  if (!f)
    eprintf("%s: %s:", argv0, path);
  for (size_t i = 0; i < n; ++i) {
    /* the space between two of them is zeros */
    for (; i && end < v[i].at; ++end)
      fputc(0, f);
    if (i && end > v[i].at) {
      if (fseek(f, (long)(v[i].at - v[0].at), SEEK_SET))
        eprintf("%s: %s:", argv0, path);
    }
    fwrite(v[i].s->data, 1, v[i].s->size, f);
    end = v[i].at + v[i].s->size;
  }
  efshut(f, path);
  free(v);
}

static void
edit(struct Elf *e)
{
  sections(e);
  symbols(e);
}

static int
archived(const char *path)
{
  char  magic[MAGIC_LEN];
  FILE *f = fopen(path, "rb");
  int   is;

  if (!f)
    return 0; /* reading it says why */
  is = fread(magic, 1, MAGIC_LEN, f) == MAGIC_LEN
       && (!memcmp(magic, MAGIC, MAGIC_LEN) || !memcmp(magic, THIN, MAGIC_LEN));
  fclose(f);
  return is;
}

/* every object of the archive changed, what is not one kept, and the index of
 * what they then define */
static void
archive(const char *in, const char *out)
{
  struct Archive a = {0};

  if (opt.binary)
    eprintf("%s: -O binary makes one file of one object, not of an archive\n", in);
  if (opt.dump.n)
    eprintf("%s: --dump-section reads one object, not an archive\n", in);
  if (opt.only.n)
    eprintf("-j is for -O binary alone\n");
  ar_load(&a, in);
  if (a.thin)
    eprintf("%s: a thin archive holds no objects, change the files it names\n", in);
  for (size_t i = 0; i < a.n; ++i) {
    struct Member *m = &a.v[i];
    struct Elf    *e;
    size_t         n, size;
    char          *name;

    if (m->size < 4 || memcmp(m->data, "\177ELF", 4))
      continue;
    n    = strlen(in) + strlen(m->name) + 3;
    name = emalloc(n);
    snprintf(name, n, "%s(%s)", in, m->name);
    e = elf_parse(name, m->data, m->size);
    edit(e);
    m->data = elf_pack(e, &size);
    m->size = size;
  }
  ar_save(&a, out, 1);
}

// ?man objcopy: copy an elf file with sections and symbols removed or renamed, or write its loaded bytes
// ?man synopsis: [-gSw] [-O binary] [-j section] [-R section] [-N symbol] [-G symbol] [--prefix-symbols=prefix] [--redefine-sym old=new] [--set-section-flags section=flags] [--strip-unneeded-symbol=symbol] [--dump-section section=file] input [output]
// ?man The output is the input when it is not given. With -O binary the output is the raw bytes of the sections
// ?man that load, and it is the only output format.
// ?man An input that is an archive has the changes made to each object in it. Its other members stay as they are,
// ?man and its symbol index is written for what the objects then define. -O binary, -j and --dump-section are
// ?man refused for an archive, and so is a thin archive, which holds no objects of its own.
// ?man -S: Remove the symbols and the debugging sections.
// ?man --strip-all: Remove the symbols and the debugging sections.
// ?man -g: Remove the debugging sections.
// ?man --strip-debug: Remove the debugging sections.
// ?man -w: The names given to -j, -R, -N and -G are patterns.
// ?man --wildcard: The names given to -j, -R, -N and -G are patterns.
// ?man -O: The output format, binary; -j is for -O binary alone.
// ?man -j: With -O binary, write only this section.
// ?man --only-section: With -O binary, write only this section.
// ?man -R: Remove this section.
// ?man --remove-section: Remove this section.
// ?man -N: Remove this symbol.
// ?man --strip-symbol: Remove this symbol.
// ?man -G: Keep this global symbol and remove the other globals.
// ?man --keep-global-symbol: Keep this global symbol and remove the other globals.
// ?man --strip-unneeded-symbol: Remove this symbol when nothing needs it.
// ?man --redefine-sym: Rename a symbol, given as old=new.
// ?man --set-section-flags: Set the flags of a section, given as section=flags, from alloc, readonly, code, merge, strings, exclude, contents, load and noload; any other word is refused with an error.
// ?man --prefix-symbols: Add the prefix to the name of every symbol.
// ?man --dump-section: Write the bytes of a section to a file, given as section=file, before anything changes.
int
main(int argc, char *argv[])
{
  const char *in = NULL, *out = NULL;
  struct Elf *e;

  argv0 = argv[0];
  for (int i = 1; i < argc; ++i) {
    if (argv[i][0] == '-' && argv[i][1])
      option(argv, &i);
    else if (!in)
      in = argv[i];
    else if (!out)
      out = argv[i];
    else
      usage();
  }
  if (!in)
    usage();
  if (!out)
    out = in;

  if (archived(in)) {
    archive(in, out);
    return 0;
  }
  e = elf_read(in);
  dump(e);
  sections(e);
  if (opt.binary) {
    write_binary(e, out);
    return 0;
  }
  if (opt.only.n)
    eprintf("%s: -j is for -O binary alone\n", argv0);
  symbols(e);
  elf_write(e, out);
  return 0;
}
