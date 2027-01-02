/* the files of the preprocessor: the command line, where headers are found,
   which were read and what -E writes */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "util.h"
#include "proc.h"
#include "cc.h"
#include "pp.h"

/* the order in which the directories are searched, as gcc and clang have it: those asked for, then
 * the headers of the compiler, which sit over those of the libc and reach them by include_next */
enum incclass { INCQUOTE, INCUSER, INCSYSTEM, INCCOMPILER, INCLIBC, INCAFTER };

struct incdir {
  const char *path;
  enum incclass class;
};

struct file {
  const char *path;
  /* where in the search path it was found, -1 when beside its includer */
  int    dir;
  size_t conds;
  bool   system;
};

struct dep {
  const char *path;
  bool        system;
};

struct fileid {
  dev_t dev;
  ino_t ino;
};

enum depmode { DEPNONE, DEPONLY, DEPALSO };

int  ppstd = 201710;
bool ppgnu = true;
/* -pedantic warns of extensions and -pedantic-errors refuses them */
static enum { LENIENT, PEDANTIC, PEDANTICERRORS } pedantry;

void
ppextension(const struct location *loc, const char *what)
{
  if (pedantry == LENIENT || ppsystem())
    return;
  if (pedantry == PEDANTICERRORS)
    error(loc, "%s", what);
  warnat(loc, "%s", what);
}
int ppincdepth;

static struct array incdirs, files, deps, onces, targets, forced, prefixmaps;
/* the gcc a program is told it is compiled by. headers ask before they use an
 * attribute, and the C libraries take every one away from a compiler that says none */
static const char *gnuc = "4.7";
/* what __STDC_HOSTED__ is */
static const char  *hosted = "1";
static struct ppbuf predefs, cmdline;
static const char  *mainfile = "<stdin>";

static enum depmode depmode;
static bool         depsystem = true, depphony, nostdinc, noos, nomarkers, dumpmacros;
static const char  *depfile;

#define MAXDEPTH 200

static void
addtext(struct ppbuf *b, const char *s)
{
  arrayaddbuf(&b->text, s, strlen(s));
}

static void
adddir(const char *path, enum incclass class)
{
  struct incdir *d, *all;
  size_t         i, n;

  d = arrayadd(&incdirs, sizeof(*d));
  /* kept in the order of the classes, each in the order given */
  all = incdirs.val;
  n   = COUNT(incdirs, struct incdir);
  for (i = n - 1; i > 0 && all[i - 1].class > class; --i)
    all[i] = all[i - 1];
  all[i] = (struct incdir){path, class};
}

/* a -I directory that is a system one too is searched only in its place
 * among those, so that it hides no header of a later -I */
static void
dropsystemuser(void)
{
  struct incdir *d = incdirs.val;
  struct stat    a, b;
  size_t         i, j, n;

  n = COUNT(incdirs, struct incdir);
  for (i = 0; i < n; ++i) {
    if (d[i].class != INCUSER || stat(d[i].path, &a) != 0)
      continue;
    for (j = i + 1; j < n; ++j)
      if (d[j].class >= INCSYSTEM && stat(d[j].path, &b) == 0 && a.st_dev == b.st_dev
          && a.st_ino == b.st_ino)
        break;
    if (j == n)
      continue;
    memmove(d + i, d + i + 1, (n - i - 1) * sizeof(*d));
    incdirs.len -= sizeof(*d);
    --n;
    --i;
  }
}

/* -D name, -D name=value and -D "name(x)=value" */
static void
define(const char *s)
{
  const char *eq = strchr(s, '=');

  addtext(&cmdline, "#define ");
  if (eq) {
    arrayaddbuf(&cmdline.text, s, eq - s);
    addtext(&cmdline, " ");
    addtext(&cmdline, eq + 1);
  } else {
    addtext(&cmdline, s);
    addtext(&cmdline, " 1");
  }
  addtext(&cmdline, "\n");
}

static bool
setstd(const char *s)
{
  static const struct {
    const char *name;
    int         version;
  } stds[] = {
      {"89", 0},
      {"90", 0},
      {"99", 199901},
      {"9x", 199901},
      {"11", 201112},
      {"1x", 201112},
      {"17", 201710},
      {"18", 201710},
      {"23", 202311},
      {"2x", 202311},
  };
  size_t i;

  ppgnu = strncmp(s, "gnu", 3) == 0;
  if (ppgnu)
    s += 3;
  else if (*s == 'c')
    ++s;
  else if (strncmp(s, "iso9899:", 8) == 0)
    s += 8 + 2;
  else
    return false;
  for (i = 0; i < countof(stds); ++i) {
    if (strcmp(s, stds[i].name) == 0) {
      ppstd = stds[i].version;
      return true;
    }
  }
  return false;
}

int
ppoption(int argc, char **argv)
{
  static const struct {
    const char *name;
    enum incclass class;
  } dirs[] = {
      {"-I", INCUSER},
      {"-internal-isystem", INCLIBC},
      {"-isystem", INCSYSTEM},
      {"-iquote", INCQUOTE},
      {"-idirafter", INCAFTER}
  };
  const char *a = argv[0], *arg;
  size_t      i, len;
  int         used;

  /* the value of an option is attached to it or is the next word */
#define VALUE(n)                                                                                   \
  do {                                                                                             \
    used = 1;                                                                                      \
    arg  = a + (n);                                                                                \
    if (!*arg) {                                                                                   \
      if (argc < 2)                                                                                \
        fatal("%s wants an argument", a);                                                          \
      arg  = argv[1];                                                                              \
      used = 2;                                                                                    \
    }                                                                                              \
  } while (0)

  if (a[0] != '-')
    return 0;
  for (i = 0; i < countof(dirs); ++i) {
    len = strlen(dirs[i].name);
    if (strncmp(a, dirs[i].name, len) == 0) {
      VALUE(len);
      adddir(arg, dirs[i].class);
      return used;
    }
  }
  if (a[1] == 'D') {
    VALUE(2);
    define(arg);
    return used;
  }
  if (a[1] == 'U') {
    VALUE(2);
    addtext(&cmdline, "#undef ");
    addtext(&cmdline, arg);
    addtext(&cmdline, "\n");
    return used;
  }
  if (strncmp(a, "-include", 8) == 0) {
    VALUE(8);
    arrayaddptr(&forced, (void *)arg);
    return used;
  }
  if (strcmp(a, "-MF") == 0) {
    VALUE(3);
    depfile = arg;
    return used;
  }
  if (strcmp(a, "-MT") == 0 || strcmp(a, "-MQ") == 0) {
    VALUE(3);
    arrayaddptr(&targets, (void *)arg);
    return used;
  }
  if (strcmp(a, "-M") == 0 || strcmp(a, "-MM") == 0) {
    depmode   = DEPONLY;
    depsystem = a[2] != 'M';
  } else if (strcmp(a, "-MD") == 0 || strcmp(a, "-MMD") == 0) {
    depmode   = DEPALSO;
    depsystem = a[2] != 'M';
  } else if (strcmp(a, "-MP") == 0) {
    depphony = true;
  } else if (strcmp(a, "-ansi") == 0) {
    setstd("c90");
  } else if (strcmp(a, "-pedantic") == 0 || strcmp(a, "-Wpedantic") == 0) {
    if (pedantry == LENIENT)
      pedantry = PEDANTIC;
  } else if (strcmp(a, "-pedantic-errors") == 0) {
    pedantry = PEDANTICERRORS;
  } else if (strcmp(a, "-nostdinc") == 0) {
    nostdinc = true;
  } else if (strcmp(a, "-ffreestanding") == 0) {
    hosted = "0";
  } else if (strcmp(a, "-fhosted") == 0) {
    hosted = "1";
  } else if (strcmp(a, "-undef") == 0) {
    noos = true;
  } else if (strcmp(a, "-P") == 0) {
    nomarkers = true;
  } else if (strcmp(a, "-lang-asm") == 0) {
    scanasm = true;
  } else if (strncmp(a, "-fgnuc-version=", 15) == 0) {
    gnuc = a + 15;
  } else if (strncmp(a, "-mregparm=", 10) == 0) {
    if (a[10] < '0' || a[10] > '3' || a[11])
      fatal("-mregparm is of 0 to 3 words");
    regwords = a[10] - '0';
  } else if (strcmp(a, "-fshort-wchar") == 0) {
    shortwchar = true;
  } else if (strcmp(a, "-dM") == 0) {
    dumpmacros = true;
  } else if ((strncmp(a, "-fmacro-prefix-map=", 19) == 0
              || strncmp(a, "-ffile-prefix-map=", 18) == 0)
             && strchr(strchr(a, '=') + 1, '=')) {
    /* -ffile-prefix-map maps __FILE__ and the paths of debug info, and -g writes none of the latter
     */
    a = strchr(a, '=') + 1;
    arrayaddbuf(&prefixmaps, &a, sizeof(a));
  } else if (strcmp(a, "-fno-pie") == 0 || strcmp(a, "-fno-PIE") == 0 || strcmp(a, "-fno-pic") == 0
             || strcmp(a, "-fno-PIC") == 0) {
    /* nothing moves what is linked */
    direct    = true;
    fixedaddr = true;
    pieflag   = false;
    piclevel  = 0;
  } else if (strcmp(a, "-fpie") == 0 || strcmp(a, "-fPIE") == 0 || strcmp(a, "-fpic") == 0
             || strcmp(a, "-fPIC") == 0) {
    /* a name this unit does not define may be in a shared object, which is
     * reached through the got */
    direct    = false;
    fixedaddr = false;
    pieflag   = a[4] == 'e' || a[4] == 'E';
    piclevel  = a[2] == 'P' ? 2 : 1;
  } else if (strcmp(a, "-ftrivial-auto-var-init=zero") == 0) {
    autozero = true;
  } else if (strcmp(a, "-fsigned-char") == 0) {
    charsign = 1;
  } else if (strcmp(a, "-funsigned-char") == 0) {
    charsign = 0;
  } else if (strncmp(a, "-std=", 5) == 0) {
    if (!setstd(a + 5))
      fatal("unknown standard '%s'", a + 5);
  } else {
    return 0;
  }
  return 1;
#undef VALUE
}

const char *
ppmapped(const char *file)
{
  const char *map, *eq;
  char       *s;
  size_t      i, n;

  /* the last map given is the first that applies */
  for (i = prefixmaps.len / sizeof(map); i > 0; --i) {
    map = *((const char **)prefixmaps.val + i - 1);
    eq  = strrchr(map, '=');
    n   = eq - map;
    if (strncmp(file, map, n) != 0)
      continue;
    s = xmalloc(strlen(eq + 1) + strlen(file + n) + 1);
    strcpy(s, eq + 1);
    strcat(s, file + n);
    return s;
  }
  return file;
}

static void
predefine(const char *name, const char *value)
{
  addtext(&predefs, "#define ");
  addtext(&predefs, name);
  addtext(&predefs, " ");
  addtext(&predefs, value);
  addtext(&predefs, "\n");
}

static void
standardmacros(void)
{
  static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char       *epoch    = getenv("SOURCE_DATE_EPOCH");
  struct tm         tm;
  time_t            now;
  char              buf[40];

  now = epoch ? (time_t)strtoll(epoch, NULL, 10) : time(NULL);
  /* a fixed epoch is told in UTC, so that two machines build the same */
  tm = *(epoch ? gmtime(&now) : localtime(&now));
  snprintf(
      buf, sizeof(buf), "\"%.3s %2d %d\"", months + 3 * tm.tm_mon, tm.tm_mday, tm.tm_year + 1900
  );
  predefine("__DATE__", buf);
  snprintf(buf, sizeof(buf), "\"%02d:%02d:%02d\"", tm.tm_hour, tm.tm_min, tm.tm_sec);
  predefine("__TIME__", buf);
  predefine("__STDC__", "1");
  /* what __has_embed gives, which is asked in any standard as __has_include is */
  predefine("__STDC_EMBED_NOT_FOUND__", "0");
  predefine("__STDC_EMBED_FOUND__", "1");
  predefine("__STDC_EMBED_EMPTY__", "2");
  predefine("__STDC_HOSTED__", hosted);
  /* the memory orders of the __atomic builtins, numbered as gcc numbers them */
  predefine("__ATOMIC_RELAXED", "0");
  predefine("__ATOMIC_CONSUME", "1");
  predefine("__ATOMIC_ACQUIRE", "2");
  predefine("__ATOMIC_RELEASE", "3");
  predefine("__ATOMIC_ACQ_REL", "4");
  predefine("__ATOMIC_SEQ_CST", "5");
  if (ppstd) {
    snprintf(buf, sizeof(buf), "%dL", ppstd);
    predefine("__STDC_VERSION__", buf);
  }
  if (scanasm)
    predefine("__ASSEMBLER__", "1");
}

static char *
joined(const char *dir, size_t len, const char *name)
{
  char *path = xmalloc(len + strlen(name) + 2);

  memcpy(path, dir, len);
  path[len] = '/';
  strcpy(path + len + 1, name);
  return path;
}

static bool
exists(const char *path, struct stat *st)
{
  return stat(path, st) == 0 && !S_ISDIR(st->st_mode);
}

/* the path of a header, or null. *dir takes its place in the search */
static char *
search(const char *name, bool angled, bool next, int *dir, bool *system)
{
  struct file   *cur = arraylast(&files, sizeof(*cur));
  struct incdir *d;
  struct stat    st;
  const char    *slash;
  char          *path;
  size_t         i = 0;

  *system = cur && cur->system;
  *dir    = -1;
  if (*name == '/') {
    path = joined("", 0, name + 1);
    if (exists(path, &st))
      return path;
    free(path);
    return NULL;
  }
  if (next && cur) {
    /* go on from where the present file was found */
    i = cur->dir + 1;
  } else if (!angled && cur) {
    slash = strrchr(cur->path, '/');
    path  = slash ? joined(cur->path, slash - cur->path, name) : joined(".", 1, name);
    if (exists(path, &st))
      return path;
    free(path);
  }
  for (; i < COUNT(incdirs, struct incdir); ++i) {
    d = ELEM(incdirs, struct incdir, i);
    if (angled && d->class == INCQUOTE)
      continue;
    path = joined(d->path, strlen(d->path), name);
    if (exists(path, &st)) {
      *dir    = i;
      *system = d->class >= INCSYSTEM;
      return path;
    }
    free(path);
  }
  return NULL;
}

static void
addfile(const char *path, int dir, bool system)
{
  struct file *f = arrayadd(&files, sizeof(*f));

  *f         = (struct file){.path = path, .dir = dir, .system = system};
  ppincdepth = COUNT(files, struct file) - 1;
}

size_t *
ppconds(void)
{
  return &((struct file *)arraylast(&files, sizeof(struct file)))->conds;
}

static void
adddep(const char *path, bool system)
{
  struct dep *d;
  size_t      i;

  for (i = 0; i < COUNT(deps, struct dep); ++i) {
    if (strcmp(ELEM(deps, struct dep, i)->path, path) == 0)
      return;
  }
  d  = arrayadd(&deps, sizeof(*d));
  *d = (struct dep){path, system};
}

void
pponce(void)
{
  struct file   *cur = arraylast(&files, sizeof(*cur));
  struct fileid *id;
  struct stat    st;

  if (stat(cur->path, &st) != 0)
    return;
  id  = arrayadd(&onces, sizeof(*id));
  *id = (struct fileid){st.st_dev, st.st_ino};
}

static bool
once(const char *path)
{
  struct fileid *id;
  struct stat    st;
  size_t         i;

  if (!onces.len || stat(path, &st) != 0)
    return false;
  for (i = 0; i < COUNT(onces, struct fileid); ++i) {
    id = ELEM(onces, struct fileid, i);
    if (id->dev == st.st_dev && id->ino == st.st_ino)
      return true;
  }
  return false;
}

/* open the header named and read it next. false when there was nothing to read */
bool
ppinclude(const char *name, bool angled, bool next, const struct location *loc)
{
  char *path;
  FILE *f;
  bool  system;
  int   dir;

  path = search(name, angled, next, &dir, &system);
  if (!path)
    error(loc, "included file '%s' not found", name);
  adddep(path, system);
  if (once(path)) {
    free(path);
    return false;
  }
  if (ppincdepth >= MAXDEPTH)
    error(loc, "#include nested too deeply");
  f = fopen(path, "r");
  if (!f)
    fatal("open %s:", path);
  /* "./x" is x in every message and dependency */
  if (strncmp(path, "./", 2) == 0)
    memmove(path, path + 2, strlen(path + 2) + 1);
  addfile(path, dir, system);
  scanfrom(path, f);
  return true;
}

char *
ppfind(const char *name, bool angled, bool *system)
{
  int dir;

  return search(name, angled, false, &dir, system);
}

void
ppdepend(char *path, bool system)
{
  adddep(path, system);
}

bool
ppfound(const char *name, bool angled, bool next)
{
  bool  system;
  int   dir;
  char *path = search(name, angled, next, &dir, &system);

  free(path);
  return path != NULL;
}

void
ppfileend(const struct location *loc)
{
  (void)loc;
  scanpop();
  files.len -= sizeof(struct file);
  ppincdepth = COUNT(files, struct file) - 1;
}

const char *
ppmainfile(void)
{
  return mainfile;
}

/* the headers of the compiler itself, beside it in the source tree or in
   lib/aruu/include of the system */
static void
compilerdirs(void)
{
  static const char *const rel[] = {"include", "../lib/aruu/include", "../include"};
  char                     self[FILENAME_MAX], *dir, *path;
  struct stat              st;
  ssize_t                  n;
  size_t                   i;

  n = proc_selfexe(self, sizeof(self) - 1);
  if (n == -1) {
    n = strlen(argv0);
    if (n > (ssize_t)sizeof(self) - 1)
      n = sizeof(self) - 1;
    memcpy(self, argv0, n);
  }
  self[n] = '\0';
  dir     = strrchr(self, '/');
  if (!dir)
    return;
  *dir = '\0';
  for (i = 0; i < countof(rel); ++i) {
    path = joined(self, strlen(self), rel[i]);
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
      free(path);
      continue;
    }
    adddir(path, INCCOMPILER);
    if (targ->headers)
      adddir(joined(path, strlen(path), targ->headers), INCCOMPILER);
  }
}

/* "-fgnuc-version=0" says no gcc at all */
static void
gnumacros(void)
{
  static const char *const name[] = {"__GNUC__", "__GNUC_MINOR__", "__GNUC_PATCHLEVEL__"};
  const char              *s      = gnuc;
  char                     num[16];
  unsigned long            v;
  size_t                   i;

  if (strcmp(s, "0") == 0)
    return;
  for (i = 0; i < countof(name); ++i) {
    v = strtoul(s, (char **)&s, 10);
    snprintf(num, sizeof(num), "%lu", v);
    predefine(name[i], num);
    s += *s == '.';
  }
  predefine("__GNUC_STDC_INLINE__", "1");
}

bool
ppsystem(void)
{
  const struct file *cur = arraylast(&files, sizeof(*cur));

  return cur && cur->system;
}

/* set the input up: what is read first is pushed last */
void
ppopen(const char *input)
{
  char       *path;
  const char *name;
  FILE       *f;
  bool        system;
  size_t      i;
  int         dir;

  tokeninit();
  ppinit();
  if (!nostdinc)
    compilerdirs();
  dropsystemuser();
  standardmacros();
  gnumacros();
  if (!noos)
    addtext(&predefs, targosmacros);
  addtext(&predefs, targ->macros);
  addtext(&predefs, targobjmacros);
  if (!typechar.u.arith.issigned)
    predefine("__CHAR_UNSIGNED__", "1");
  predefine(
      "__WCHAR_TYPE__",
      targ->typewchar == &typeint    ? "int"
      : targ->typewchar == &typeuint ? "unsigned int"
                                     : "unsigned short"
  );
  predefine("__SIZEOF_WCHAR_T__", shortwchar ? "2" : "4");
  if (piclevel) {
    predefine("__PIC__", piclevel == 2 ? "2" : "1");
    predefine("__pic__", piclevel == 2 ? "2" : "1");
  }
  if (pieflag) {
    predefine("__PIE__", piclevel == 2 ? "2" : "1");
    predefine("__pie__", piclevel == 2 ? "2" : "1");
  }

  if (input && strcmp(input, "-") != 0) {
    f = fopen(input, "r");
    if (!f)
      fatal("open %s:", input);
    mainfile = input;
  } else {
    f = stdin;
  }
  addfile(mainfile, -1, false);
  scanfrom(mainfile, f);
  /* standard input is no file for a rule to wait on */
  if (f != stdin)
    adddep(mainfile, false);

  for (i = COUNT(forced, char *); i-- > 0;) {
    name = *ELEM(forced, char *, i);
    /* sought as "name" would be from a file of the working directory */
    path = NULL;
    f    = fopen(name, "r");
    if (f) {
      dir    = -1;
      system = false;
    } else {
      path = search(name, false, false, &dir, &system);
      if (path)
        f = fopen(path, "r");
      if (!f)
        fatal("open %s:", name);
      name = path;
    }
    adddep(name, system);
    addfile(name, dir, system);
    scanfrom(name, f);
  }

  addfile("<command line>", -1, false);
  scanmem("<command line>", cmdline.text.val ? cmdline.text.val : "", cmdline.text.len);
  addfile("<built-in>", -1, true);
  scanmem("<built-in>", predefs.text.val, predefs.text.len);
}

/* whether a space must keep two tokens from being read as one */
static bool
glued(const char *a, const char *b)
{
  static const char pairs[][3] = {"++", "--", "->", "<<", ">>", "&&", "||", "##", "//", "/*", ".."};
  unsigned char     x, y;
  size_t            i;

  if (!a || !*a || !*b)
    return false;
  x = a[strlen(a) - 1];
  y = b[0];
  if ((isalnum(x) || x == '_') && (isalnum(y) || y == '_'))
    return true;
  if (isdigit((unsigned char)*a) && y == '.')
    return true;
  if (y == '=' && strchr("+-*/%&|^<>=!", x))
    return true;
  for (i = 0; i < countof(pairs); ++i) {
    if (x == pairs[i][0] && y == pairs[i][1])
      return true;
  }
  return false;
}

/* whether a is a number that takes a sign written against it into itself, as one ending in an e does.
 * two tokens of a source never stand so, since they were read as one, so a replacement made them touch */
static bool
takessign(const char *a, const char *b)
{
  if (!a || !*a || (*b != '+' && *b != '-'))
    return false;
  if (!isdigit((unsigned char)a[0]) && !(a[0] == '.' && isdigit((unsigned char)a[1])))
    return false;
  return strchr("eEpP", a[strlen(a) - 1]) != NULL;
}

/* what -E writes: the tokens line by line, with markers that keep the place */
void
ppwrite(FILE *f)
{
  const char *file = mainfile, *prev = NULL, *s;
  size_t      line = 1;
  /* where the last token would end if it stood in the source */
  struct location end = {0};
  bool            bol = true, marked = false;

  for (; tok.kind != TEOF; next()) {
    if (tok.kind == TNEWLINE) {
      if (!bol)
        fputc('\n', f), ++line, bol = true;
      continue;
    }
    if (nomarkers) {
      /* the lines of the source are kept apart by their newlines */
    } else if (!marked || strcmp(file, tok.loc.file) != 0 || tok.loc.line < line
               || tok.loc.line > line + 8) {
      if (!bol)
        fputc('\n', f);
      file = tok.loc.file;
      line = tok.loc.line;
      fprintf(f, "# %zu \"%s\"\n", line, file);
      bol = marked = true;
    } else {
      for (; line < tok.loc.line; ++line, bol = true)
        fputc('\n', f);
    }
    s = ppspell(&tok);
    /* a pragma made by _Pragma has a line of its own */
    if (!bol && tok.bol && tok.kind == THASH)
      fputc('\n', f), ++line, bol = true;
    /* tokens which touch in their source may touch in the output */
    if (!bol
        && (tok.space || takessign(prev, s)
            || (glued(prev, s) && !tok.touch
                && !(tok.loc.file == end.file && tok.loc.line == end.line && tok.loc.col == end.col)
            )))
      fputc(' ', f);
    fputs(s, f);
    end = tok.loc;
    end.col += strlen(s);
    prev = s;
    bol  = false;
  }
  if (!bol)
    fputc('\n', f);
}

bool
ppdumpsmacros(void)
{
  return dumpmacros;
}

bool
ppdepsonly(void)
{
  return depmode == DEPONLY;
}

/* a name as make reads it */
static size_t
writename(FILE *f, const char *s)
{
  size_t n = 0;

  for (; *s; ++s, ++n) {
    if (*s == ' ' || *s == '\t' || *s == '#')
      fputc('\\', f), ++n;
    else if (*s == '$')
      fputc('$', f), ++n;
    fputc(*s, f);
  }
  return n;
}

/* the dependency file, when one was asked for. out serves -M without -MF */
void
ppdeps(FILE *out)
{
  struct dep *d;
  const char *base, *dot;
  char       *name;
  FILE       *f = out;
  size_t      i, col = 0, len;

  if (depmode == DEPNONE)
    return;
  base = strrchr(mainfile, '/');
  base = base ? base + 1 : mainfile;
  dot  = strrchr(base, '.');
  len  = dot ? (size_t)(dot - base) : strlen(base);
  name = xmalloc(len + 3);
  memcpy(name, base, len);
  if (!depfile && depmode == DEPALSO) {
    strcpy(name + len, ".d");
    depfile = name;
  }
  if (depfile && strcmp(depfile, "-") != 0) {
    f = fopen(depfile, "w");
    if (!f)
      fatal("open %s:", depfile);
  }
  if (!targets.len) {
    char *object = xmalloc(len + 3);

    memcpy(object, base, len);
    strcpy(object + len, ".o");
    arrayaddptr(&targets, object);
  }
  for (i = 0; i < COUNT(targets, char *); ++i) {
    if (i)
      fputc(' ', f), ++col;
    col += writename(f, *ELEM(targets, char *, i));
  }
  fputc(':', f), ++col;
  for (i = 0; i < COUNT(deps, struct dep); ++i) {
    d = ELEM(deps, struct dep, i);
    if (d->system && !depsystem)
      continue;
    if (col + strlen(d->path) > 76) {
      fputs(" \\\n", f);
      col = 0;
    }
    fputc(' ', f), ++col;
    col += writename(f, d->path);
  }
  fputc('\n', f);
  /* a header that is gone must not stop make */
  for (i = 1; depphony && i < COUNT(deps, struct dep); ++i) {
    d = ELEM(deps, struct dep, i);
    if (d->system && !depsystem)
      continue;
    writename(f, d->path);
    fputs(":\n", f);
  }
  if (f != out && (ferror(f) || fclose(f) != 0))
    fatal("write %s:", depfile);
}
