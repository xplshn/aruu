/* see LICENSE file for copyright and license details */

/* the relocations of elf files. builds look at them to see that a shared
 * object needs nothing relocated at load */

#include "../obj/elfobj.h"
#include "../obj/machine.h"
#include "util.h"

#include <stdio.h>

static void
usage(void)
{
  eprintf("usage: %s -r [-W] file ...\n", argv0);
}

/* one without a name keeps its number, after the machine so that a search for
 * any relocation of it still finds it */
static void
type(const struct Machine *m, uint32_t t, char *out, size_t size)
{
  if (m && t < m->nrelocs && m->relocs[t])
    snprintf(out, size, "R_%s_%s", m->name, m->relocs[t]);
  else
    snprintf(out, size, "R_%s_%u", m ? m->name : "UNKNOWN", (unsigned)t);
}

/* the columns of the two classes, as scripts that read them expect */
static const struct Layout {
  const char *heading;
  int         width; /* of a word in digits */
  const char *gap;   /* between the value of a symbol and its name */
} layouts[] = {
    {" Offset     Info    Type                Sym. Value  Symbol's Name", 8, "   "},
    {"    Offset             Info             Type               Symbol's Value  Symbol's Name",
     16,
     " "},
};

static void
entry(const struct Elf *e, const struct ElfSection *s, const struct Machine *machine, size_t i)
{
  const struct Layout     *l     = &layouts[e->wide];
  const struct ElfSection *table = s->link < e->nsec ? e->sec[s->link] : NULL;
  struct ElfReloc          r     = elf_reloc(e, s, i);
  uint64_t info = e->wide ? (uint64_t)r.sym << 32 | r.type : (uint64_t)r.sym << 8 | r.type;
  char     name[48];

  type(machine, r.type, name, sizeof(name));
  printf(
      "%0*llx  %0*llx ", l->width, (unsigned long long)r.off, l->width, (unsigned long long)info
  );
  if (r.sym && table && (table->type == SHT_SYMTAB || table->type == SHT_DYNSYM)) {
    struct ElfSymbol m = elf_symbol_in(e, table, r.sym);

    printf(
        "%-22s %0*llx%s%s",
        name,
        l->width,
        (unsigned long long)m.value,
        l->gap,
        m.type == STT_SECTION && m.sec ? m.sec->name : m.name
    );
    if (s->type == SHT_RELA)
      printf(
          " %c %llx",
          r.addend < 0 ? '-' : '+',
          (unsigned long long)(r.addend < 0 ? -(uint64_t)r.addend : (uint64_t)r.addend)
      );
  } else if (s->type == SHT_RELA) {
    printf("%-34s%llx", name, (unsigned long long)r.addend);
  } else {
    printf("%s", name);
  }
  putchar('\n');
}

static void
relocations(const char *path)
{
  struct Elf           *e       = elf_read(path);
  const struct Machine *machine = machine_find(e->machine);
  int                   found   = 0;

  for (size_t i = 1; i < e->nsec; ++i) {
    const struct ElfSection *s = e->sec[i];

    if (!elf_is_reloc(s))
      continue;
    found = 1;
    printf(
        "\nRelocation section '%s' at offset 0x%llx contains %zu entries:\n",
        s->name,
        (unsigned long long)s->off,
        elf_nrelocs(e, s)
    );
    printf("%s%s\n", layouts[e->wide].heading, s->type == SHT_RELA ? " + Addend" : "");
    for (size_t k = 0; k < elf_nrelocs(e, s); ++k)
      entry(e, s, machine, k);
  }
  if (!found)
    printf("\nThere are no relocations in this file.\n");
}

// ?man readelf: print the relocations of elf files
// ?man synopsis: -r [-W] file ...
// ?man Each file gets its relocations, or a line that says it has none.
// ?man -r: Print the relocations. It is the only action, so it is required.
// ?man -W: Accepted, and changes nothing.
int
main(int argc, char *argv[])
{
  int relocs = 0;

  ARGBEGIN
  {
    case 'r':
      relocs = 1;
      break;
    case 'W':
      break;
    default:
      usage();
  }
  ARGEND

  if (!relocs || !argc)
    usage();
  for (int i = 0; i < argc; ++i)
    relocations(argv[i]);
  return fshut(stdout, "<stdout>");
}
