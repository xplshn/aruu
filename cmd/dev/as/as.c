/* the assembler: reads the files, lays them out and writes one object */

#include "as.h"
#include "directives.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* more errors than this say nothing new */
#define ERRORS_MAX 20

static int errors;

static void
report(struct Loc at, const char *kind, const char *fmt, va_list ap)
{
  fprintf(stderr, "%s:%d: %s: ", at.file, at.line, kind);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
}

static void
count(void)
{
  if (++errors == ERRORS_MAX) {
    fputs("as: too many errors\n", stderr);
    exit(1);
  }
}

void
as_error_at(struct Loc at, const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  report(at, "error", fmt, ap);
  va_end(ap);
  count();
}

void
as_error(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  report(source_loc(), "error", fmt, ap);
  va_end(ap);
  count();
}

void
as_warning(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  report(source_loc(), "warning", fmt, ap);
  va_end(ap);
}

int
as_errors(void)
{
  return errors;
}

static void
usage(FILE *f)
{
  fputs("usage: as [-t machine] [-o object] [-I dir] [--defsym name=value] [-f elf|macho] file...\n", f);
}

static void
defsym(const char *arg)
{
  const char        *p    = arg;
  const struct Name *name = read_name(&p);
  struct Expr       *e = NULL;

  if (!name || *p++ != '=' || !(e = expr_read(&p)) || *p)
    error("--defsym takes name=value");
  symbol_set(symbol_get(name), e);
}

static const struct Arch *const archs[] = {
    [TC_ARCH_X64]     = &x64_arch,
    [TC_ARCH_AARCH64] = &aarch64_arch,
    [TC_ARCH_RISCV64] = &riscv64_arch,
};

const struct Arch *arch;

/* a name as the stages of cc take it, which may end in an abi as x86_64-sysv does */
static const struct Arch *
arch_named(const char *name)
{
  for (size_t i = 0; i < ARRAY_SIZE(archs); ++i) {
    size_t n = archs[i] ? strlen(archs[i]->name) : 0;

    if (n && !strncmp(name, archs[i]->name, n) && (!name[n] || name[n] == '-'))
      return archs[i];
  }
  error("unknown machine %s", name);
  return NULL;
}

int code_bits = 64;
int code_gcc;
int elf32;

/* options of gas that change nothing here */
static int
harmless(const char *a)
{
  static const char *const prefixes[] = {"--64",       "-march=",         "-mtune=",
                                         "-W",         "--warn",          "--noexecstack",
                                         "-K",         "--fatal-warnings", "-Q",
                                         "--divide",   "-mrelax-relocations="};

  for (size_t i = 0; i < ARRAY_SIZE(prefixes); ++i)
    if (strncmp(a, prefixes[i], strlen(prefixes[i])) == 0)
      return 1;
  return 0;
}

// ?man as: assemble a source file into an object file
// ?man synopsis: [-t machine] [-o object] [-I dir] [--defsym name=value] [-f elf|macho] [--32] [--64] [--code16gcc] [-v] [--help] file...
// ?man The files are read one after another as one source. With no file, or the name -, it reads standard input.
// ?man The object is elf unless -f macho is given. The object is a.out when -o is not given.
// ?man The machine is x86_64, aarch64 or riscv64, the one cc was built for unless -t is given.
// ?man -t: Assemble for this machine, named as cc names it.
// ?man -o: Write the object to this file.
// ?man -I: Search this directory for the sources that are included.
// ?man -f: Write the object in this format, elf or macho.
// ?man --defsym: Define the symbol name with the value given.
// ?man --32: Write a 32-bit elf object.
// ?man --code16gcc: Start as after .code16gcc, for what -m16 compiles.
// ?man --64: accepted; the object is 64-bit unless --32 is given.
// ?man --debug-prefix-map: Accepted with old=new, as clang gives it; no debug sections are written, so nothing is mapped.
// ?man -v: Print the version, the same as --version.
// ?man --help: Print the usage line
// ?man the flags that other assemblers take and this one does not need, such as -march=, -mtune=, -W, --warn, --noexecstack, -K, --fatal-warnings, -Q, --divide and -mrelax-relocations=, are accepted and change nothing.
int
main(int argc, char *argv[])
{
  const char *output = "a.out";
  int         macho = TC_TARGET_PLATFORM == TC_PLATFORM_APPLE, i;
  FILE       *f;
  char       *s;

  arch = archs[TC_TARGET_ARCH];
  for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; ++i) {
    const char *a = argv[i], *v;

    if (strcmp(a, "--") == 0) {
      ++i;
      break;
    }
    if (strcmp(a, "--help") == 0) {
      usage(stdout);
      return 0;
    }
    if (strcmp(a, "-v") == 0 || strcmp(a, "--version") == 0) {
      show_version("as", TC_TARGET_ARCH);
      return 0;
    }
    if (a[1] == 'o' || a[1] == 'I' || a[1] == 'f' || a[1] == 't' || strcmp(a, "--defsym") == 0) {
      v = a[1] != '-' && a[2] ? a + 2 : argv[++i];
      if (!v)
        error("%s takes an argument", a);
      if (a[1] == 'o')
        output = v;
      else if (a[1] == 'I')
        source_include_dir(v);
      else if (a[1] == '-')
        defsym(v);
      else if (a[1] == 't')
        arch = arch_named(v);
      else if (!strcmp(v, "elf") || !strcmp(v, "macho"))
        macho = v[0] == 'm';
      else
        error("unknown format %s", v);
    } else if (!strcmp(a, "--32")) {
      elf32     = 1;
      code_bits = 32;
    } else if (!strcmp(a, "--code16gcc")) {
      code_bits = 16;
      code_gcc  = 1;
    } else if (strcmp(a, "--debug-prefix-map") == 0) {
      /* clang gives this with the -ffile-prefix-map of the build. this assembler writes no debug
       * sections, so there is no path in the object to map; the map is still checked, not dropped */
      if (!argv[i + 1] || !strchr(argv[i + 1], '='))
        error("--debug-prefix-map takes old=new");
      ++i;
    } else if (!harmless(a)) {
      error("unknown option %s", a);
    }
  }
  if (arch != &x64_arch && (macho || elf32 || code_bits != 64))
    error("%s has only 64 bit elf objects", arch->name);
  directives_start(macho);
  /* the files are one source, so the last goes on the stack first */
  if (i == argc)
    source_file("-");
  for (int j = argc - 1; j >= i; --j)
    source_file(argv[j]);

  while ((s = source_next(NULL)))
    statement(s);
  directives_end();
  if (errors)
    return 1;
  layout(!macho);
  if (errors)
    return 1;

  if (!(f = fopen(output, "wb")))
    error("%s: %s", output, strerror(errno));
  if ((macho ? write_macho(f) : write_elf(f)) | fclose(f)) {
    remove(output);
    return 1;
  }
  return 0;
}
