/* ld: the options and the order of the work */

#include "script.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

struct Options     opt = {.maxpage = 0x1000, .commonpage = 0x1000, .merge = 1};
int                errors;
const struct Arch *arch;

/* -T, -Ttext and their kind, kept until the machine is known */
static const char **scripts, **version_scripts, **dynamic_lists;
static size_t       nscripts, nversion_scripts, ndynamic_lists;

/* inputs are read once every -L is known */
static struct {
  const char *name;
  int         library, whole, statically;
}            *inputs;
static size_t ninputs;

static struct {
  const char *section;
  uint64_t    at;
} placed[16];
static size_t nplaced;

static void
report(const char *fmt, va_list ap)
{
  size_t n = strlen(fmt);

  fputs("ld: ", stderr);
  vfprintf(stderr, fmt, ap);
  /* a format that ends in a colon asks why */
  if (n && fmt[n - 1] == ':') {
    fputc(' ', stderr);
    perror(NULL);
  } else {
    fputc('\n', stderr);
  }
}

void
error(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  report(fmt, ap);
  va_end(ap);
  ++errors;
}

void
fatal(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  report(fmt, ap);
  va_end(ap);
  exit(1);
}

static void
input(const char *name, int library)
{
  inputs                     = ereallocarray(inputs, ninputs + 1, sizeof(*inputs));
  inputs[ninputs].name       = name;
  inputs[ninputs].library    = library;
  inputs[ninputs].statically = opt.static_libs;
  inputs[ninputs++].whole    = opt.whole_archive;
}

/* the directories of -rpath, as the loader takes them: one after another */
static void
runpath(const char *dir)
{
  size_t had = opt.rpath ? strlen(opt.rpath) + 1 : 0, n = strlen(dir) + 1;
  char  *all = emalloc(had + n);

  if (had) {
    memcpy(all, opt.rpath, had - 1);
    all[had - 1] = ':';
  }
  memcpy(all + had, dir, n);
  opt.rpath = all;
}

static void
usage(void)
{
  fputs(
      "usage: ld [-r] [-static] [-o file] [-e entry] [-T script] [-L dir] [-l library]\n"
      "          [-shared -Bsymbolic] [-soname name] [--version-script file]\n"
      "          [-m emulation] [-Ttext addr] [-Map file] [-s] [-S] [--gc-sections]\n"
      "          [--emit-relocs] [--build-id] [--whole-archive] [--defsym name=value]\n"
      "          [--force-group-allocation] [--discard-none] file...\n",
      stderr
  );
  exit(1);
}

static const struct {
  const char *name;
  int         machine;
  uint64_t    base;
} emulations[] = {
    {"elf_x86_64", EM_X86_64, 0x400000},
    {"elf_i386", EM_386, 0x08048000},
    {"aarch64linux", EM_AARCH64, 0x400000},
    {"aarch64elf", EM_AARCH64, 0x400000},
    {"elf64lriscv", EM_RISCV, 0x10000},
    {"armelf_linux_eabi", EM_ARM, 0x10000},
    {"armelf", EM_ARM, 0x10000},
};

static void
emulation(const char *name)
{
  for (size_t i = 0; i < sizeof(emulations) / sizeof(emulations[0]); ++i)
    if (!strncmp(name, emulations[i].name, strlen(emulations[i].name))) {
      opt.machine = emulations[i].machine;
      arch        = arch_find(opt.machine);
      return;
    }
  fatal("unknown emulation %s", name);
}

static uint64_t
number(const char *s)
{
  char    *end;
  uint64_t v = strtoull(s, &end, 0);

  if (!*s || *end) {
    /* addresses after -T are hexadecimal with or without 0x */
    v = strtoull(s, &end, 16);
    if (!*s || *end)
      fatal("bad number %s", s);
  }
  return v;
}

static void
place(const char *section, uint64_t at)
{
  if (nplaced == sizeof(placed) / sizeof(placed[0]))
    fatal("too many sections are given an address");
  placed[nplaced].section = section;
  placed[nplaced++].at    = at;
}

/* --defsym is an assignment of the script language */
static void
defsym(const char *text)
{
  char *s = emalloc(strlen(text) + 2);

  sprintf(s, "%s;", text);
  script_parse("--defsym", s);
}

static void
keep_symbol(const char *name)
{
  symbol_require(symbol_get(name), NULL);
}

/* the value of an option given as -o x, --option x or --option=x. NULL if the
 * argument is another one */
static const char *
value(char ***argv, const char *name)
{
  const char *a    = **argv + 1;
  size_t      n    = strlen(name);
  int         both = n > 1 && *a == '-'; /* long ones take one dash or two */

  a += both;
  if (strncmp(a, name, n))
    return NULL;
  if (a[n] == '=' && n > 1)
    return a + n + 1;
  if (!a[n]) {
    if (!*++*argv)
      fatal("-%s wants a value", name);
    return **argv;
  }
  /* one letter options may have the value attached */
  return n == 1 ? a + n : NULL;
}

static int
is(const char *arg, const char *name)
{
  if (arg[0] != '-')
    return 0;
  return !strcmp(arg + 1, name) || (arg[1] == '-' && !strcmp(arg + 2, name));
}

/* options that change nothing in what this linker makes */
static int
ignored(char ***argv)
{
  static const char *const plain[] = {
      "nostdlib",
      "as-needed",
      "no-as-needed",
      "start-group",
      "end-group",
      "(",
      ")",
      "warn-common",
      "fatal-warnings",
      "no-warn-rwx-segments",
      "no-ld-generated-unwind-info",
      "eh-frame-hdr",
      "no-eh-frame-hdr",
      "g",
      "nostdlib",
      "X",
      "x",
      "d",
      "dc",
      "dp",
      "relax",
      "no-relax",
      "add-needed",
      "EL",
      "no-add-needed",
      "enable-new-dtags",
      "warn-shared-textrel",
      "be8",
      "no-warn-mismatch",
      "O1",
      "O2",
      "O0",
      "sort-common",
      "no-gc-sections-keep",
  };
  static const char *const valued[] = {
      "plugin",
      "plugin-opt",
      "rpath-link",
      "orphan-handling",
      "sysroot",
      "sort-section",
  };
  const char *a = **argv;

  for (size_t i = 0; i < sizeof(plain) / sizeof(plain[0]); ++i)
    if (is(a, plain[i]))
      return 1;
  for (size_t i = 0; i < sizeof(valued) / sizeof(valued[0]); ++i)
    if (value(argv, valued[i]))
      return 1;
  return 0;
}

static void
keyword(const char *z)
{
  if (!strncmp(z, "max-page-size=", 14))
    opt.maxpage = number(z + 14);
  else if (!strncmp(z, "common-page-size=", 17))
    opt.commonpage = number(z + 17);
  else if (!strcmp(z, "execstack"))
    opt.exec_stack = 1;
  else if (!strcmp(z, "noexecstack"))
    opt.exec_stack = -1;
  else if (!strcmp(z, "muldefs"))
    opt.allow_multiple = 1;
  else if (!strcmp(z, "defs"))
    opt.no_undefined = 1;
}

static void
arguments(char **argv)
{
  const char *v;

  for (; *argv; ++argv) {
    const char *a = *argv;

    if (*a != '-' || !a[1]) {
      input(a, 0);
    } else if (is(a, "r") || is(a, "i") || is(a, "relocatable")) {
      opt.relocatable = 1;
    } else if (is(a, "static") || is(a, "Bstatic") || is(a, "dn")) {
      opt.static_libs = 1;
    } else if (is(a, "Bdynamic") || is(a, "dy") || is(a, "call_shared")) {
      opt.static_libs = 0;
    } else if (is(a, "pie") || is(a, "pic-executable")) {
      opt.pie = 1;
    } else if (is(a, "no-pie")) {
      opt.pie = 0;
    } else if (is(a, "no-dynamic-linker")) {
      opt.interp = NULL;
    } else if ((v = value(&argv, "dynamic-linker"))) {
      opt.interp = v;
    } else if ((v = value(&argv, "rpath")) || (v = value(&argv, "R"))) {
      runpath(v);
    } else if (is(a, "no-undefined")) {
      opt.no_undefined = 1;
    } else if (is(a, "E") || is(a, "export-dynamic")) {
      opt.export_dynamic = 1;
    } else if (is(a, "no-export-dynamic")) {
      opt.export_dynamic = 0;
    } else if (is(a, "shared") || is(a, "Bshareable")) {
      opt.shared = 1;
    } else if (is(a, "Bsymbolic")) {
      opt.bsymbolic = 1;
    } else if ((v = value(&argv, "soname")) || (v = value(&argv, "h"))) {
      opt.soname = v;
    } else if ((v = value(&argv, "hash-style"))) {
      opt.hash_style = !strcmp(v, "sysv")  ? HASH_SYSV
                       : !strcmp(v, "gnu") ? HASH_GNU
                                           : HASH_SYSV | HASH_GNU;
    } else if ((v = value(&argv, "version-script"))) {
      version_scripts =
          ereallocarray(version_scripts, nversion_scripts + 1, sizeof(*version_scripts));
      version_scripts[nversion_scripts++] = v;
    } else if ((v = value(&argv, "dynamic-list"))) {
      dynamic_lists = ereallocarray(dynamic_lists, ndynamic_lists + 1, sizeof(*dynamic_lists));
      dynamic_lists[ndynamic_lists++] = v;
    } else if ((v = value(&argv, "exclude-libs"))) {
      if (strcmp(v, "ALL"))
        fatal("--exclude-libs takes ALL alone");
      opt.exclude_libs = 1;
    } else if (is(a, "s") || is(a, "strip-all")) {
      opt.strip = 1;
    } else if (is(a, "S") || is(a, "strip-debug")) {
      opt.strip_debug = 1;
    } else if (is(a, "q") || is(a, "emit-relocs")) {
      opt.emit_relocs = 1;
    } else if (is(a, "force-group-allocation")) {
      opt.force_groups = 1;
    } else if (is(a, "discard-none")) {
      opt.discard_none = 1;
    } else if (is(a, "gc-sections")) {
      opt.gc = 1;
    } else if (is(a, "no-gc-sections")) {
      opt.gc = 0;
    } else if (is(a, "whole-archive")) {
      opt.whole_archive = 1;
    } else if (is(a, "no-whole-archive")) {
      opt.whole_archive = 0;
    } else if (is(a, "allow-multiple-definition")) {
      opt.allow_multiple = 1;
    } else if (is(a, "N") || is(a, "omagic")) {
      opt.omagic = 1;
    } else if (is(a, "n") || is(a, "nmagic")) {
      opt.nmagic = 1;
    } else if (is(a, "v") || is(a, "version")) {
      puts("ld (aruu)");
      exit(0);
    } else if (is(a, "help")) {
      usage();
    } else if (!strncmp(a, "--build-id", 10) || !strcmp(a, "-build-id")) {
      opt.build_id = !strstr(a, "=none");
    } else if (ignored(&argv)) {
      continue;
    } else if ((v = value(&argv, "output")) || (v = value(&argv, "o"))) {
      opt.output = v;
    } else if ((v = value(&argv, "entry"))) {
      opt.entry = v;
    } else if ((v = value(&argv, "library-path")) || (v = value(&argv, "L"))) {
      opt.libdir                = ereallocarray(opt.libdir, opt.nlibdir + 1, sizeof(*opt.libdir));
      opt.libdir[opt.nlibdir++] = v;
    } else if ((v = value(&argv, "library")) || (v = value(&argv, "l"))) {
      input(v, 1);
    } else if ((v = value(&argv, "script"))) {
      scripts             = ereallocarray(scripts, nscripts + 1, sizeof(*scripts));
      scripts[nscripts++] = v;
    } else if ((v = value(&argv, "Map"))) {
      opt.map = v;
    } else if ((v = value(&argv, "defsym"))) {
      defsym(v);
    } else if ((v = value(&argv, "undefined"))) {
      keep_symbol(v);
    } else if ((v = value(&argv, "image-base")) || (v = value(&argv, "Ttext-segment"))) {
      opt.image_base = number(v);
    } else if ((v = value(&argv, "section-start"))) {
      const char *eq = strchr(v, '=');

      if (!eq)
        fatal("--section-start wants name=address");
      place(estrndup(v, eq - v), number(eq + 1));
    } else if ((v = value(&argv, "Ttext"))) {
      place(".text", number(v));
    } else if ((v = value(&argv, "Tdata"))) {
      place(".data", number(v));
    } else if ((v = value(&argv, "Tbss"))) {
      place(".bss", number(v));
    } else if ((v = value(&argv, "T"))) {
      scripts             = ereallocarray(scripts, nscripts + 1, sizeof(*scripts));
      scripts[nscripts++] = v;
    } else if ((v = value(&argv, "m"))) {
      emulation(v);
    } else if ((v = value(&argv, "z"))) {
      keyword(v);
    } else if ((v = value(&argv, "u"))) {
      keep_symbol(v);
    } else if ((v = value(&argv, "e"))) {
      opt.entry = v;
    } else {
      fatal("unknown option %s", a);
    }
  }
}

static void
build_id_note(void)
{
  static uint8_t note[36] = {4, 0, 0, 0, 20, 0, 0, 0, 3, 0, 0, 0, 'G', 'N', 'U', 0};
  struct InSec  *s;

  if (!opt.build_id || opt.relocatable)
    return;
  s       = internal_section(".note.gnu.build-id", SHT_NOTE, SHF_ALLOC, 4);
  s->data = note;
  s->size = sizeof(note);
}

static char *
contents(const char *path)
{
  char *text = NULL;
  FILE *f    = fopen(path, "r");

  if (!f)
    fatal("cannot open the script %s:", path);
  for (size_t n = 0;; n += 4096) {
    size_t got;

    text          = erealloc(text, n + 4097);
    got           = fread(text + n, 1, 4096, f);
    text[n + got] = '\0';
    if (got < 4096)
      break;
  }
  if (ferror(f))
    fatal("cannot read the script %s:", path);
  fclose(f);
  return text;
}

static void
default_layout(void)
{
  /* a shared object and a pie are put anywhere, so are laid out from 0 */
  if (!opt.image_base && !opt.shared && !opt.pie) {
    opt.image_base = 0x400000;
    for (size_t i = 0; i < sizeof(emulations) / sizeof(emulations[0]); ++i)
      if (emulations[i].machine == opt.machine) {
        opt.image_base = emulations[i].base;
        break;
      }
  }
  for (size_t i = 0; i < nscripts; ++i)
    script_parse(scripts[i], contents(scripts[i]));
  for (size_t i = 0; i < nversion_scripts; ++i)
    script_versions(version_scripts[i], contents(version_scripts[i]));
  for (size_t i = 0; i < ndynamic_lists; ++i)
    script_dynamic_list(dynamic_lists[i], contents(dynamic_lists[i]));
  if (!script.has_sections && !opt.relocatable)
    script_parse("the built in script", script_default());
  for (size_t i = 0; i < nplaced; ++i) {
    struct Expr *e     = ecalloc(1, sizeof(*e));
    int          found = 0;

    e->op  = E_NUM;
    e->num = placed[i].at;
    for (struct Stmt *st = script.stmts; st; st = st->next)
      if (st->kind == ST_OUTPUT && !strcmp(st->out->name, placed[i].section)) {
        st->out->addr = e;
        found         = 1;
      }
    if (!found) {
      struct Stmt *st = stmt_new(ST_OUTPUT);

      st->out       = outsec_new(placed[i].section);
      st->out->addr = e;
      *script.tail  = st;
      script.tail   = &st->next;
    }
  }
}

// ?man ld: link object files and archives into an executable or a relocatable object
// ?man synopsis: [-r] [--static] [-pie] [-o file] [-e entry] [-T script] [-L dir] [-l library] [--shared] [-Bsymbolic] [--dynamic-list file] [--exclude-libs ALL] [--soname name] [--version-script file] [-m emulation] [--Ttext addr] [--Map file] [-s] [-S] [--gc-sections] [--emit-relocs] [--build-id] [--whole-archive] [--defsym name=value] [--force-group-allocation] [--discard-none] file...
// ?man The files are read in the order given. An archive gives only the members that define a name still missing.
// ?man An argument @name stands for the words of the file name.
// ?man The output is a.out when -o is not given. With -pie a program may be put anywhere. One that uses shared objects,
// ?man names its loader or refers to _DYNAMIC is adjusted and bound when it starts. Any other holds no address that
// ?man would have to be adjusted: one that does is refused.
// ?man -r: Write a relocatable object, combining the inputs without linking them.
// ?man --pie: Write a program that may be put anywhere.
// ?man --dynamic-linker: Name the loader of the program.
// ?man --no-undefined: Refuse a shared object that leaves a name to whatever loads it (-z defs).
// ?man -rpath: Search dir for the shared objects the output asks for (-R). Each use adds one.
// ?man --export-dynamic: Offer every name of the program to the shared objects, not only what they ask for (-E).
// ?man --static: Link without shared objects (-Bstatic, -dn and -call_shared name the same modes).
// ?man --shared: Write a shared object. A program or an object loaded before may define its names in their place.
// ?man -Bsymbolic: The shared object means its own definitions.
// ?man --dynamic-list: The names listed in file, as { name; pattern*; }; are the only ones a program may take the place of. A program offers them.
// ?man --exclude-libs: With ALL, a shared object offers no name that an archive defines.
// ?man --soname: Name the shared object name.
// ?man --version-script: Read the symbol versions from file.
// ?man -o: Write the output to file.
// ?man -e: The entry symbol, by name.
// ?man -T: Read the linker script.
// ?man -L: Search dir for the libraries given with -l.
// ?man -l: Link the library, searched for in the directories given with -L.
// ?man -m: The emulation: elf_x86_64, elf_i386, aarch64linux, aarch64elf, elf64lriscv, armelf_linux_eabi or armelf.
// ?man -Ttext addr: Place the text section at the address.
// ?man -Tdata addr: Place the data section at the address.
// ?man -Tbss addr: Place the bss section at the address.
// ?man --image-base addr: Load the program from the address up.
// ?man --section-start name=addr: Place a section at an address.
// ?man --Map: Write a map of the link to file.
// ?man --defsym: Define the symbol name with the value.
// ?man -u: Treat the symbol as undefined, so that an archive member that defines it is taken.
// ?man -s: Leave out the symbols.
// ?man --strip-all: Leave out the symbols.
// ?man -S: Leave out the debugging sections.
// ?man --strip-debug: Leave out the debugging sections.
// ?man -q: Keep the relocations in the output.
// ?man --emit-relocs: Keep the relocations in the output.
// ?man --force-group-allocation: With -r, place the members of section groups as any other section.
// ?man --discard-none: Keep the temporary labels in the symbol table.
// ?man --gc-sections: Leave out the sections nothing refers to.
// ?man --whole-archive: Take every member of the archives that follow.
// ?man --build-id: Write a build id note; --build-id=none writes none.
// ?man --hash-style: The hash table, sysv or gnu (the DT_GNU_HASH table).
// ?man -z: A linker option, such as noexecstack or common-page-size=.
// ?man -v: Print the version.
// ?man --version: Print the version
// ?man the flags that other linkers take and this one does not need, such as -as-needed and -start-group, are accepted and change nothing.
// ?man Any other option is an error.
struct Words {
  char **v;
  size_t n, cap;
};

static void
word(struct Words *w, char *s)
{
  if (w->n == w->cap) {
    w->cap = w->cap ? 2 * w->cap : 64;
    w->v   = ereallocarray(w->v, w->cap, sizeof(*w->v));
  }
  w->v[w->n++] = s;
}

/* an argument, or for @name the words of that file in its place, which may
 * name more. quotes and backslashes keep what would end a word */
static void
expand(struct Words *w, char *arg, int depth)
{
  FILE *f = arg && arg[0] == '@' ? fopen(arg + 1, "r") : NULL;

  if (!f) {
    word(w, arg);
    return;
  }
  if (depth > 16)
    fatal("%s: too many files of arguments inside one another", arg);
  for (;;) {
    char  *s = NULL;
    size_t n = 0, cap = 0;
    int    c, quote = 0, any = 0;

    while ((c = getc(f)) != EOF && strchr(" \t\r\n", c))
      ;
    for (; c != EOF && (quote || !strchr(" \t\r\n", c)); c = getc(f)) {
      any = 1;
      if (c == quote) {
        quote = 0;
        continue;
      }
      if (!quote && (c == '"' || c == '\'')) {
        quote = c;
        continue;
      }
      if (c == '\\' && (c = getc(f)) == EOF)
        break;
      if (n + 2 > cap) {
        cap = cap ? 2 * cap : 64;
        s   = erealloc(s, cap);
      }
      s[n++] = c;
    }
    if (!any)
      break;
    if (!s)
      s = ecalloc(1, 1);
    s[n] = '\0';
    expand(w, s, depth + 1);
  }
  if (ferror(f))
    fatal("cannot read %s:", arg + 1);
  fclose(f);
}

int
main(int argc, char *argv[])
{
  (void)argc;
  static char    name[] = "ld";
  struct Words   words  = {0};
  struct Symbol *d;

  argv0 = name;
  if (!argv[1])
    usage();
  opt.hash_style = HASH_SYSV | HASH_GNU;
  for (char **a = argv + 1; *a; ++a)
    expand(&words, *a, 0);
  word(&words, NULL);
  arguments(words.v);
  for (size_t i = 0; i < ninputs; ++i) {
    opt.whole_archive = inputs[i].whole;
    opt.static_libs   = inputs[i].statically;
    if (inputs[i].library)
      input_library(inputs[i].name);
    else
      input_file(inputs[i].name, 0);
  }
  if (!opt.output)
    opt.output = "a.out";
  if (!opt.machine)
    fatal("nothing to link");
  if (opt.pie && (opt.shared || opt.relocatable))
    fatal("-pie makes a program, not a shared or relocatable object");
  arch = arch_find(opt.machine);
  symbols_resolve();

  build_id_note();
  default_layout();
  symbols_resolve();
  allocate_common();
  merge_properties();
  dynamic_names();
  relocs_gc();
  merge_sections();
  d           = symbol_find("_DYNAMIC");
  opt.dynamic = opt.shared || (opt.pie && (nneeded || opt.interp || (d && d->ref)));
  if (opt.shared && !opt.no_undefined)
    dynamic_leave();
  relocs_scan();
  if (opt.dynamic)
    dynamic_prepare();
  layout_prepare();
  if (opt.shared || opt.pie)
    relocs_relative();
  layout();
  if (opt.map)
    layout_map(opt.map);
  if (!errors)
    output_write();
  return errors != 0;
}
