/* see LICENSE file for copyright and license details */

/* the operations of ar on the archive archive.c reads and writes */

#include "archive.h"

#include "util.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static struct {
  int         op, verbose, full_path, thin, no_index, quiet;
  int         after; /* of a and b */
  const char *relpos;
} opt;

static void
drop(struct Archive *a, size_t at)
{
  memmove(a->v + at, a->v + at + 1, (a->n - at - 1) * sizeof(*a->v));
  --a->n;
}

static int
same(const struct Member *m, const char *arg)
{
  if (opt.full_path)
    return !strcmp(m->name, arg);
  return !strcmp(ar_base_name(m->name), ar_base_name(arg));
}

static size_t
find(const struct Archive *a, const char *arg)
{
  size_t i = 0;

  while (i < a->n && !same(&a->v[i], arg))
    ++i;
  return i;
}

/* the member a file replaces: one that was in the archive before this command. a member this
 * command added has no header yet, so two files of one base name, such as arch/emit.o and
 * isa/emit.o, both go in */
static size_t
find_old(const struct Archive *a, const char *arg)
{
  size_t i = 0;

  while (i < a->n && (!a->v[i].hdr || !same(&a->v[i], arg)))
    ++i;
  return i;
}

/* where new and moved members go */
static size_t
position(const struct Archive *a)
{
  size_t i;

  if (!opt.relpos)
    return a->n;
  i = find(a, opt.relpos);
  if (i == a->n)
    eprintf("no member %s\n", opt.relpos);
  return i + opt.after;
}

/* puts the file at path in the archive, at pos unless it replaces one */
static void
add(struct Archive *a, const char *path, size_t *pos)
{
  struct Member m = {0};
  size_t        i;

  m.data = ar_read_file(path, &m.size);
  /* a thin archive takes the members of a thin archive, not the archive */
  if (a->thin && m.size >= MAGIC_LEN
      && (!memcmp(m.data, THIN, MAGIC_LEN) || !memcmp(m.data, MAGIC, MAGIC_LEN))) {
    struct Archive inner = {0};

    if (memcmp(m.data, THIN, MAGIC_LEN))
      eprintf("%s: a thin archive cannot point into a full one\n", path);
    ar_load(&inner, path);
    for (size_t k = 0; k < inner.n; ++k)
      add(a, inner.v[k].name, pos);
    free(inner.v);
    return;
  }
  m.name = estrdup(a->thin || opt.full_path ? path : ar_base_name(path));
  i      = opt.op == 'r' ? find_old(a, path) : a->n;
  if (opt.verbose)
    printf("%c - %s\n", i < a->n ? 'r' : 'a', path);
  if (i < a->n)
    a->v[i] = m;
  else
    ar_insert(a, (*pos)++, m);
}

static void
describe(const struct Member *m)
{
  const struct Header *h    = m->hdr;
  unsigned             mode = strtoul(h->mode, NULL, 8);
  char                 when[32], bits[] = "rwxrwxrwx";
  time_t               t = ar_decimal(h->date, sizeof(h->date));

  for (int i = 0; i < 9; ++i)
    if (!(mode & 0400 >> i))
      bits[i] = '-';
  strftime(when, sizeof(when), "%b %e %H:%M %Y", gmtime(&t));
  printf(
      "%s %llu/%llu %6llu %s ",
      bits,
      (unsigned long long)ar_decimal(h->uid, sizeof(h->uid)),
      (unsigned long long)ar_decimal(h->gid, sizeof(h->gid)),
      (unsigned long long)m->size,
      when
  );
}

static void
extract(const struct Member *m)
{
  const char *name = opt.full_path ? m->name : ar_base_name(m->name);
  FILE       *f;

  /* nothing an archive says may write outside the directory */
  if (name[0] == '/' || !strcmp(name, "..") || !strncmp(name, "../", 3) || strstr(name, "/../"))
    eprintf("%s: refusing to write outside this directory\n", name);
  if (opt.verbose)
    printf("x - %s\n", name);
  if (!(f = fopen(name, "wb")) || fwrite(m->data, 1, m->size, f) != m->size || fclose(f))
    eprintf("%s:", name);
}

/* t, p and x, on the members named or on all of them */
static int
show(struct Archive *a, int argc, char **argv)
{
  char *found  = ecalloc(argc ? argc : 1, 1);
  int   status = 0;

  if (a->thin && opt.op == 'x')
    eprintf("a thin archive holds nothing to extract\n");
  for (size_t i = 0; i < a->n; ++i) {
    struct Member *m = &a->v[i];
    int            k = 0;

    while (k < argc && (found[k] || !same(m, argv[k])))
      ++k;
    if (argc) {
      if (k == argc)
        continue;
      found[k] = 1;
    }
    if (opt.op == 't') {
      if (opt.verbose)
        describe(m);
      puts(m->name);
    } else if (opt.op == 'p') {
      if (opt.verbose)
        printf("\n<%s>\n\n", m->name);
      ar_fill(m);
      fwrite(m->data, 1, m->size, stdout);
    } else {
      extract(m);
    }
  }
  for (int k = 0; k < argc; ++k)
    if (!found[k]) {
      weprintf("no member %s\n", argv[k]);
      status = 1;
    }
  free(found);
  return status;
}

static int
change(struct Archive *a, int argc, char **argv)
{
  struct Archive moved  = {0};
  int            status = 0;
  size_t         pos;

  if (opt.op == 'r' || opt.op == 'q') {
    pos = position(a);
    for (int k = 0; k < argc; ++k)
      add(a, argv[k], &pos);
    return 0;
  }
  for (int k = 0; k < argc; ++k) {
    size_t i = find(a, argv[k]);

    if (i == a->n) {
      weprintf("no member %s\n", argv[k]);
      status = 1;
      continue;
    }
    if (opt.verbose)
      printf("%c - %s\n", opt.op, argv[k]);
    if (opt.op == 'm')
      ar_insert(&moved, moved.n, a->v[i]);
    drop(a, i);
  }
  if (opt.op == 'm') {
    pos = position(a);
    for (size_t i = 0; i < moved.n; ++i)
      ar_insert(a, pos++, moved.v[i]);
  }
  return status;
}

// ?man ar: create, modify and extract from archives of object files
// ?man synopsis: [--thin] {d|m|p|q|r|t|x|s}[abcDiPsSTuv] [member] archive [file ...]
// ?man The operation is one letter and the modifiers follow it. A missing archive is
// ?man created, with a symbol index unless -S is given, so that the linker can find
// ?man the members that define a name. The members are written
// ?man without dates, owners or permissions, so the same input gives the same archive.
// ?man --thin: Make a thin archive, the same as -T, and it must come first.
// ?man -d: Delete the named members from the archive.
// ?man -m: Move the named members to the end of the archive, or with -a or -b to the place of the position argument.
// ?man -p: Print the named members to stdout.
// ?man -q: Append the named files without looking for members they replace.
// ?man -r: Replace the named members, or append the files that are not in the archive.
// ?man -t: List the members, or only the named ones.
// ?man -x: Extract the named members, or all of them, into the current directory.
// ?man -s: Write the symbol index, alone or with another operation.
// ?man -a: Put the files after the member given in the position argument.
// ?man -b: Put the files before the member given in the position argument.
// ?man -i: Put the files before the member given in the position argument, as -b.
// ?man -c: Do not say that an archive is being created.
// ?man -D: Always on, so the output is the same for the same input.
// ?man -u: Accepted, and changes nothing, since a member has no date.
// ?man -P: Use the full path of each file as its member name.
// ?man -S: Do not write the symbol index.
// ?man -T: Make a thin archive: its members are stored by the path of the file, not copied in.
// ?man -v: Print each member as it is handled.
static void
usage(void)
{
  eprintf("usage: %s [--thin] {d|m|p|q|r|t|x|s}[abcDiPsSTuv] [member] archive [file ...]\n", argv0);
}

int
main(int argc, char **argv)
{
  struct Archive a = {0};
  const char    *ops, *path;
  int            status, positioned = 0, reindex = 0;

  argv0 = argv[0];
  --argc, ++argv;
  if (argc && !strcmp(*argv, "--version")) {
    puts("ar (aruu)");
    return 0;
  }
  if (argc && !strcmp(*argv, "--thin")) {
    opt.thin = 1;
    --argc, ++argv;
  }
  if (argc < 2)
    usage();
  ops = *argv;
  --argc, ++argv;
  for (ops += *ops == '-'; *ops; ++ops) {
    switch (*ops) {
      case 'd':
      case 'm':
      case 'p':
      case 'q':
      case 'r':
      case 't':
      case 'x':
        if (opt.op)
          usage();
        opt.op = *ops;
        break;
      case 'a':
        positioned = 1;
        opt.after  = 1;
        break;
      case 'b':
      case 'i':
        positioned = 1;
        break;
      case 'c':
        opt.quiet = 1;
        break;
      case 'D':
        break; /* always so */
      case 'u':
        break; /* a member has no date, so none is newer than a file */
      case 'P':
        opt.full_path = 1;
        break;
      case 's':
        reindex = 1;
        break;
      case 'S':
        opt.no_index = 1;
        break;
      case 'T':
        opt.thin = 1;
        break;
      case 'v':
        opt.verbose = 1;
        break;
      default:
        usage();
    }
  }
  if ((!opt.op && !reindex) || argc < 1 + positioned)
    usage();
  if (positioned) {
    opt.relpos = *argv;
    --argc, ++argv;
  }
  path = *argv;
  --argc, ++argv;

  if (!ar_load(&a, path)) {
    if (opt.op != 'r' && opt.op != 'q')
      eprintf("%s: no such archive\n", path);
    if (!opt.quiet)
      weprintf("creating %s\n", path);
  }
  if (opt.thin && !a.thin) {
    if (a.n)
      eprintf("%s: a full archive cannot be made thin\n", path);
    a.thin = 1;
  }

  if (opt.op == 't' || opt.op == 'p' || opt.op == 'x') {
    status = show(&a, argc, argv);
  } else {
    status = opt.op ? change(&a, argc, argv) : 0;
    ar_save(&a, path, !opt.no_index);
  }
  return status | (fshut(stdout, "<stdout>") != 0);
}
