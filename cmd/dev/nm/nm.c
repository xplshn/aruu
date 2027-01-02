/* see LICENSE file for copyright and license details */

/* the symbols of elf files, one a line: value, size when asked, the letter of
 * what it is and the name */

#include "../obj/elfobj.h"
#include "../obj/machine.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BY_NAME, BY_ADDRESS, AS_FOUND };

static int order = BY_NAME, sizes, all, externals, undefined_only, defined_only;

/* the long names that stand for a letter */
static struct {
  const char *name;
  char        letter[3];
} longs[] = {
    {"--defined-only", "-U"},
    {"--numeric-sort", "-n"},
    {"--print-size", "-S"},
    {"--no-sort", "-p"},
};

static void
usage(void)
{
  eprintf("usage: %s [-aguSnpU] [--defined-only] file ...\n", argv0);
}

static char
letter(const struct ElfSymbol *s)
{
  int  local = s->bind == STB_LOCAL;
  char c;

  if (s->bind == STB_WEAK) {
    c = s->type == STT_OBJECT ? 'v' : 'w';
    return elf_undefined(s) ? c : c - 'a' + 'A';
  }
  if (elf_undefined(s))
    return 'U';
  if (s->type == STT_GNU_IFUNC)
    return 'i';
  if (s->bind == STB_GNU_UNIQUE)
    return 'u';
  if (s->shndx == SHN_COMMON)
    return 'C';
  if (!s->sec)
    c = s->shndx == SHN_ABS ? 'a' : '?';
  else if (s->sec->flags & SHF_EXECINSTR)
    c = 't';
  else if (s->sec->type == SHT_NOBITS)
    c = 'b';
  else if (!(s->sec->flags & SHF_ALLOC))
    return 'n';
  else
    c = s->sec->flags & SHF_WRITE ? 'd' : 'r';
  return local || c == '?' ? c : c - 'a' + 'A';
}

/* what is printed for a value. a common symbol has no place yet, and its
 * value says only how to align it */
static uint64_t
shown(const struct ElfSymbol *s)
{
  return s->shndx == SHN_COMMON ? s->size : s->value;
}

static int
listed(const struct Machine *machine, const struct ElfSymbol *s)
{
  if (undefined_only && !elf_undefined(s))
    return 0;
  if (defined_only && elf_undefined(s))
    return 0;
  if (externals && s->bind == STB_LOCAL)
    return 0;
  if (all)
    return 1;
  if (s->type == STT_SECTION || s->type == STT_FILE || !*s->name)
    return 0;
  return !(s->name[0] == '$' && machine && machine->mapping);
}

static int
byname(const void *a, const void *b)
{
  const struct ElfSymbol *x = *(struct ElfSymbol *const *)a, *y = *(struct ElfSymbol *const *)b;
  int                     c = strcmp(x->name, y->name);

  /* the same name twice goes by where it is */
  if (!c)
    c = (shown(x) > shown(y)) - (shown(x) < shown(y));
  return c ? c : (x->index > y->index) - (x->index < y->index);
}

static int
byaddress(const void *a, const void *b)
{
  const struct ElfSymbol *x = *(struct ElfSymbol *const *)a, *y = *(struct ElfSymbol *const *)b;

  if (elf_undefined(x) != elf_undefined(y))
    return elf_undefined(x) ? -1 : 1;
  if (shown(x) != shown(y))
    return shown(x) < shown(y) ? -1 : 1;
  return byname(a, b);
}

static void
list(const char *path)
{
  struct Elf        *e     = elf_read(path);
  struct ElfSymbol **v     = ereallocarray(NULL, e->nsym ? e->nsym : 1, sizeof(*v));
  int                width = e->wide ? 16 : 8;
  size_t             n     = 0;

  for (size_t i = 1; i < e->nsym; ++i) {
    e->sym[i]->index = i;
    if (listed(machine_find(e->machine), e->sym[i]))
      v[n++] = e->sym[i];
  }
  if (!e->symtab)
    weprintf("%s: %s: no symbols\n", argv0, path);
  if (order != AS_FOUND)
    qsort(v, n, sizeof(*v), order == BY_NAME ? byname : byaddress);
  for (size_t i = 0; i < n; ++i) {
    const struct ElfSymbol *s = v[i];

    if (elf_undefined(s))
      printf("%*s", width, "");
    else
      printf("%0*llx", width, (unsigned long long)shown(s));
    if (sizes && !elf_undefined(s))
      printf(" %0*llx", width, (unsigned long long)s->size);
    else if (sizes)
      printf(" %*s", width, "");
    /* a section symbol goes by its section */
    printf(" %c %s\n", letter(s), s->type == STT_SECTION && s->sec ? s->sec->name : s->name);
  }
  free(v);
}

// ?man nm: list the symbols of elf files
// ?man synopsis: [-aguSnpU] [--defined-only] [--numeric-sort] [--print-size] [--no-sort] file ...
// ?man Each symbol is one line: its value in hex, its size when -S is given, a letter
// ?man for what it is (upper case when global, lower case when local, u when undefined)
// ?man and its name. With more than one file each is headed by its name, and a file
// ?man with no symbols says so on stderr.
// ?man The symbols are sorted by name, a name given twice by where it is, unless -p or -n
// ?man changes that. Section and file symbols, and the mapping symbols of arm, are left out unless -a is given.
// ?man -a: List every symbol, section and file symbols included.
// ?man -g: List only the global symbols.
// ?man -u: List only the undefined symbols.
// ?man -U: List only the defined symbols, the same as --defined-only.
// ?man -S: Print the size of each symbol after its value.
// ?man -n: Sort by address, the same as --numeric-sort.
// ?man -v: Sort by address, as -n.
// ?man -p: List the symbols in the order they are in the file, the same as --no-sort.
int
main(int argc, char *argv[])
{
  for (int i = 1; i < argc && strcmp(argv[i], "--"); ++i)
    for (size_t k = 0; k < LEN(longs); ++k)
      if (strcmp(argv[i], longs[k].name) == 0)
        argv[i] = longs[k].letter;

  ARGBEGIN
  {
    case 'a':
      all = 1;
      break;
    case 'g':
      externals = 1;
      break;
    case 'u':
      undefined_only = 1;
      break;
    case 'U':
      defined_only = 1;
      break;
    case 'S':
      sizes = 1;
      break;
    case 'n':
    case 'v':
      order = BY_ADDRESS;
      break;
    case 'p':
      order = AS_FOUND;
      break;
    default:
      usage();
  }
  ARGEND

  if (!argc)
    usage();
  for (int i = 0; i < argc; ++i) {
    if (argc > 1)
      printf("\n%s:\n", argv[i]);
    list(argv[i]);
  }
  return fshut(stdout, "<stdout>");
}
