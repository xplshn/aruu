/* see LICENSE file for copyright and license details */

/* what the linux kernel asks of an object after compiling it and before
 * linking it: the places it patches while running are listed in sections of
 * their own, and some instructions are changed. its own objtool also checks
 * the stack of every function, which changes nothing and is not done here.
 * what an instruction looks like is in arch */

#include "arch.h"
#include "../obj/elfobj.h"
#include "../strs.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the names the kernel and its objects agree on */
#define TRAMPOLINE   "__SCT__" /* what a static call calls */
#define KEY          "__SCK__" /* and what says which function that is now */
#define PI_COPY      "__pi_"   /* before the names in position independent copies */
#define JUMP_TABLE   "__jump_table"
#define CALL_TABLE   ".static_call_sites"
#define THUNK_TABLE  ".retpoline_sites"
#define RETURN_TABLE ".return_sites"

/* sections of code that must not be instrumented, and how the names of the
 * functions instrumentation calls begin */
static const char *const uninstrumented[]  = {".noinstr.text", ".entry.text", ".cpuidle.text"};
static const char *const instrumentation[] = {
    "__sanitizer_cov_",
    "__tsan_",
    "__msan_",
    "ftrace_likely_update",
};

/* a jump label is where the jump is, where it goes and its key, the last a
 * word and the others 32 bits. the low bits of the key carry flags */
enum { LABEL_CODE = 0, LABEL_KEY = 8, LABEL_OFF = 2 };

/* a call or jump of the object */
struct Site {
  struct Insn        insn;
  struct ElfSection *sec;
  struct ElfSymbol  *to;
};

struct Object {
  struct Elf        *elf;
  const struct Arch *arch;
  struct Site       *sites;
  size_t             nsites;
  int                module;
};

/* every call and jump, the jumps and then the calls, each in the order of the
 * sections and their relocations. the tables then come out as the kernel
 * objtool writes them */
static void
find_sites(struct Object *o)
{
  struct Elf *e   = o->elf;
  size_t      cap = 0;

  for (int calls = 0; calls <= 1; ++calls)
    for (size_t i = 1; i < e->nsec; ++i) {
      const struct ElfSection *relocs = e->sec[i];
      struct ElfSection       *code;

      if (!elf_is_reloc(relocs) || relocs->info >= e->nsec
          || !((code = e->sec[relocs->info])->flags & SHF_EXECINSTR))
        continue;
      for (size_t k = 0; k < elf_nrelocs(e, relocs); ++k) {
        struct ElfReloc r = elf_reloc(e, relocs, k);
        struct Site     s = {.sec = code};

        if (!r.sym || r.sym >= e->nsym
            || !o->arch->branch(code->data, code->size, r.off, r.type, &s.insn)
            || s.insn.call != calls)
          continue;
        s.to = e->sym[r.sym];
        if (o->nsites == cap)
          o->sites = ereallocarray(o->sites, cap = cap ? cap * 2 : 64, sizeof(*o->sites));
        o->sites[o->nsites++] = s;
      }
    }
}

/* the instruction becomes one that does nothing, and so do its relocations */
static void
erase(struct Object *o, struct ElfSection *sec, uint64_t at, int length)
{
  struct ElfSection *relocs = elf_relocs_of(o->elf, sec);

  o->arch->nop(sec->data + at, length);
  if (!relocs)
    return;
  for (size_t i = 0; i < elf_nrelocs(o->elf, relocs); ++i) {
    struct ElfReloc r = elf_reloc(o->elf, relocs, i);

    if (r.off >= at && r.off < at + length) {
      r.type = 0; /* none, on every machine */
      elf_set_reloc(o->elf, relocs, i, r);
    }
  }
}

/* a section of entries with relocations, or null when the object has it
 * already */
static struct ElfSection *
new_table(
    struct Object      *o,
    const char         *name,
    size_t              count,
    size_t              entry,
    uint64_t            flags,
    struct ElfSection **relocs
)
{
  struct ElfSection *s;

  if (elf_section(o->elf, name)) {
    weprintf("%s: %s: already has %s\n", argv0, o->elf->path, name);
    return NULL;
  }
  s = elf_add_section(o->elf, name, SHT_PROGBITS, SHF_ALLOC | flags, count * entry, entry, entry);
  *relocs = elf_add_relocs(o->elf, s);
  return s;
}

/* a word of a table that will hold the distance from itself to the symbol */
static void
point(struct Object *o, struct ElfSection *relocs, uint64_t at, size_t symbol, int64_t addend)
{
  elf_add_reloc(o->elf, relocs, (struct ElfReloc){at, symbol, o->arch->pc32, addend});
}

/* a word of a table pointing at a place in the code */
static void
point_at(struct Object *o, struct ElfSection *relocs, uint64_t at, const struct Site *s)
{
  if (!o->arch->labels) {
    point(o, relocs, at, elf_section_symbol(o->elf, s->sec), s->insn.at);
    return;
  }
  elf_add_symbol(o->elf, "", s->sec, STB_LOCAL, STT_NOTYPE)->value = s->insn.at;
  point(o, relocs, at, o->elf->nsym - 1, 0);
}

/* the name a symbol has in the copy of the kernel it belongs to */
static const char *
plain_name(const struct ElfSymbol *s)
{
  return hasprefix(s->name, PI_COPY) ? s->name + strlen(PI_COPY) : s->name;
}

static int
to_indirect_thunk(const struct Object *o, const struct Site *s)
{
  return o->arch->indirect_thunk && hasprefix(plain_name(s->to), o->arch->indirect_thunk);
}

static int
to_return_thunk(const struct Object *o, const struct Site *s)
{
  return o->arch->return_thunk && !s->insn.call
         && strcmp(plain_name(s->to), o->arch->return_thunk) == 0;
}

/* a table of the addresses of the sites that wants is true of */
static void
list_sites(
    struct Object *o, const char *name, int (*wants)(const struct Object *, const struct Site *)
)
{
  struct ElfSection *table, *relocs;
  size_t             count = 0, at = 0;

  for (size_t i = 0; i < o->nsites; ++i)
    count += wants(o, &o->sites[i]) != 0;
  if (!count || !(table = new_table(o, name, count, 4, 0, &relocs)))
    return;
  for (size_t i = 0; i < o->nsites; ++i)
    if (wants(o, &o->sites[i])) {
      point_at(o, relocs, at, &o->sites[i]);
      at += 4;
    }
}

static void
retpolines(struct Object *o)
{
  list_sites(o, THUNK_TABLE, to_indirect_thunk);
}

static void
returns(struct Object *o)
{
  list_sites(o, RETURN_TABLE, to_return_thunk);
}

/* the symbol of the key of a trampoline */
static size_t
key_of(struct Object *o, const struct ElfSymbol *trampoline)
{
  struct Elf *e    = o->elf;
  size_t      len  = strlen(trampoline->name) + 1, i;
  char       *name = emalloc(len);

  snprintf(name, len, KEY "%s", trampoline->name + strlen(TRAMPOLINE));
  for (i = 1; i < e->nsym && strcmp(e->sym[i]->name, name); ++i)
    ;
  if (i == e->nsym) {
    /* a module may call without being allowed to change the call, which the
     * kernel reads from the trampoline standing where the key would */
    if (!o->module)
      eprintf("%s: %s: no symbol %s for a static call\n", argv0, e->path, name);
    for (i = 1; e->sym[i] != trampoline; ++i)
      ;
  }
  free(name);
  return i;
}

/* each static call: where it is, and its key */
static void
static_calls(struct Object *o)
{
  struct ElfSection *table, *relocs;
  size_t             count = 0, at = 0;

  for (size_t i = 0; i < o->nsites; ++i)
    count += hasprefix(o->sites[i].to->name, TRAMPOLINE);
  /* the kernel rewrites the low bits of a key in a module */
  if (!count || !(table = new_table(o, CALL_TABLE, count, 8, SHF_WRITE, &relocs)))
    return;
  for (size_t i = 0; i < o->nsites; ++i) {
    const struct Site *s = &o->sites[i];
    size_t             key;

    if (!hasprefix(s->to->name, TRAMPOLINE))
      continue;
    key = key_of(o, s->to);
    point_at(o, relocs, at, s);
    /* the low bit says the call was a jump in the tail of a function */
    point(o, relocs, at + 4, key, !s->insn.call);
    at += 8;
  }
}

/* code that must not be instrumented loses the calls instrumentation put
 * there */
static void
noinstr(struct Object *o)
{
  for (size_t i = 0; i < o->nsites; ++i) {
    const struct Site *s  = &o->sites[i];
    size_t             in = 0, called = 0;

    while (in < LEN(uninstrumented) && strcmp(s->sec->name, uninstrumented[in]))
      ++in;
    while (called < LEN(instrumentation) && !hasprefix(s->to->name, instrumentation[called]))
      ++called;
    if (s->insn.call && in < LEN(uninstrumented) && called < LEN(instrumentation))
      erase(o, s->sec, s->insn.at, s->insn.length);
  }
}

/* a jump label is a jump the kernel turns on and off while running. the
 * compiler can only write the jump: one that starts off says so in its key,
 * and is made to do nothing here */
static void
jump_labels(struct Object *o)
{
  struct Elf        *e     = o->elf;
  struct ElfSection *table = elf_section(e, JUMP_TABLE), *relocs;
  size_t             entry = LABEL_KEY + (e->wide ? 8 : 4), entries;
  struct ElfReloc   *code, *key;

  if (!table || !(relocs = elf_relocs_of(e, table)))
    return;
  if (table->size % entry)
    eprintf("%s: %s: a %s of the wrong size\n", argv0, e->path, JUMP_TABLE);
  entries = table->size / entry;
  code    = ecalloc(entries + 1, sizeof(*code));
  key     = ecalloc(entries + 1, sizeof(*key));
  for (size_t i = 0; i < elf_nrelocs(e, relocs); ++i) {
    struct ElfReloc  r  = elf_reloc(e, relocs, i);
    struct ElfReloc *to = r.off % entry == LABEL_CODE  ? &code[r.off / entry]
                          : r.off % entry == LABEL_KEY ? &key[r.off / entry]
                                                       : NULL;

    /* a difference may take two relocations, what it is to first */
    if (r.off / entry < entries && to && !to->sym)
      *to = r;
  }
  for (size_t i = 0; i < entries; ++i) {
    const struct ElfSymbol *s  = NULL;
    uint64_t                at = 0;
    int                     length;

    if (!(key[i].addend & LABEL_OFF))
      continue;
    if (!code[i].sym || code[i].sym >= e->nsym || !(s = e->sym[code[i].sym])->sec
        || (at = s->value + code[i].addend) >= s->sec->size)
      eprintf("%s: %s: a jump label of no instruction\n", argv0, e->path);
    if ((length = o->arch->jump(s->sec->data + at, s->sec->size - at)))
      erase(o, s->sec, at, length);
    else if (!o->arch->idle(s->sec->data + at, s->sec->size - at))
      eprintf(
          "%s: %s: %s+%#llx: a jump label that is no jump\n",
          argv0,
          e->path,
          s->sec->name,
          (unsigned long long)at
      );
  }
  free(code);
  free(key);
}

/* what can be asked for, in the order it is done. the checks change nothing
 * in the object and are taken as done. what is not here would change it and
 * is refused */
static const struct {
  const char *name;
  void (*run)(struct Object *);
} actions[] = {
    {"--hacks=noinstr", noinstr},
    {"--hacks=jump_label", jump_labels},
    {"--static-call", static_calls},
    {"--retpoline", retpolines},
    {"--rethunk", returns},
    {"--module", NULL},
    {"--uaccess", NULL},
    {"--stackval", NULL},
    {"--noabs", NULL},
    {"--noinstr", NULL},
    {"--sls", NULL},
    {"--werror", NULL},
    {"--Werror", NULL},
    {"--no-unreachable", NULL},
    {"--link", NULL},
    {"--backtrace", NULL},
    {"--stats", NULL},
    {"--verbose", NULL},
    {"--dry-run", NULL},
};

#define HACKS "--hacks="

static void
usage(void)
{
  eprintf(
      "usage: %s [%snoinstr,jump_label] [--static-call] [--retpoline] [--rethunk]\n"
      "       [--module] [--dry-run] [checks that change nothing] object\n",
      argv0,
      HACKS
  );
}

static size_t
action(const char *name)
{
  size_t i = 0;

  while (i < LEN(actions) && strcmp(name, actions[i].name))
    ++i;
  if (i == LEN(actions))
    eprintf("%s: %s is not written yet\n", argv0, name);
  return i;
}

/* --hacks=a,b is --hacks=a and --hacks=b */
static void
ask_hacks(const char *list, int *asked)
{
  char *copy = estrdup(list);

  for (char *h = strtok(copy, ","); h; h = strtok(NULL, ",")) {
    size_t n    = sizeof(HACKS) + strlen(h);
    char  *name = emalloc(n);

    snprintf(name, n, HACKS "%s", h);
    asked[action(name)] = 1;
    free(name);
  }
  free(copy);
}

// ?man objtool: change an object for the linux kernel, as the kernel's objtool does before linking
// ?man synopsis: [--hacks=noinstr,jump_label] [--static-call] [--retpoline] [--rethunk] [--module] [--dry-run] [checks that change nothing] object
// ?man Objtool rewrites the object in place. The object is an elf relocatable file with symbols, of x86-64, aarch64 or riscv64,
// ?man and it is written back under the same name with every change the options ask for.
// ?man The stack of each function is not checked, as the kernel's objtool checks it, and nothing is changed that was not asked for.
// ?man --hacks: The changes to make, as a comma list of noinstr and jump_label
// ?man noinstr erases the calls that instrumentation put in code that must not be instrumented: the sections .noinstr.text,
// ?man .entry.text and .cpuidle.text, and calls to the functions named __sanitizer_cov_, __tsan_, __msan_ and ftrace_likely_update.
// ?man jump_label makes a jump that the kernel switches on and off do nothing when its key says it starts off. A label that is no jump is an error.
// ?man --static-call: Write the table .static_call_sites of the calls to static call trampolines, with the key of each.
// ?man --retpoline: Write the table .retpoline_sites of the calls to indirect thunks.
// ?man --rethunk: Write the table .return_sites of the jumps to the return thunk.
// ?man --module: The object is a module, so a static call whose key is not in it is allowed; the trampoline stands where the key would.
// ?man --dry-run: Do what is asked and do not write the object.
// ?man ### Checks that change nothing
// ?man The options --uaccess, --stackval, --noabs, --noinstr, --sls, --werror, --Werror, --no-unreachable, --link, --backtrace, --stats
// ?man and --verbose are accepted and change nothing. --noinstr is one of them and is not --hacks=noinstr, which makes the change.
// ?man ## DIAGNOSTICS
// ?man
// ?man 0
// ?man : The object is written, or nothing was asked for that changes it.
// ?man
// ?man 1
// ?man : An option is not known, the file is not an elf object with symbols of a known machine, or a change cannot be made.
int
main(int argc, char *argv[])
{
  static const struct Arch *const arches[]            = {&arch_x64, &arch_aarch64, &arch_riscv64};
  int                             asked[LEN(actions)] = {0};
  const char                     *path                = NULL;
  struct Object                   o                   = {0};

  argv0 = argv[0];
  for (int i = 1; i < argc; ++i) {
    if (argv[i][0] != '-') {
      if (path)
        usage();
      path = argv[i];
    } else if (hasprefix(argv[i], HACKS)) {
      ask_hacks(argv[i] + strlen(HACKS), asked);
    } else {
      asked[action(argv[i])] = 1;
    }
  }
  if (!path)
    usage();

  o.elf = elf_read(path);
  for (size_t i = 0; i < LEN(arches); ++i)
    if (arches[i]->machine->elf == o.elf->machine)
      o.arch = arches[i];
  if (!o.arch || o.elf->type != ET_REL || !o.elf->symtab)
    eprintf("%s: %s: not an object with symbols of a machine known here\n", argv0, path);
  o.module = asked[action("--module")];
  find_sites(&o);
  for (size_t i = 0; i < LEN(actions); ++i)
    if (asked[i] && actions[i].run)
      actions[i].run(&o);
  free(o.sites);
  if (!asked[action("--dry-run")])
    elf_write(o.elf, path);
  return 0;
}
