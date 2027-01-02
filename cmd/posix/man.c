/* see LICENSE file for copyright and license details */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <regex.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "util.h"
#include "wexec.h"

#define MANPATH_DEFAULT PREFIX "/share/man"

enum {
  WIDTH_MAX = 78, /* lines of text wider than this are hard to read */
  STAGES = 7 /* mdoc, pictures, tables, equations, the formatter, what writes pages and the pager */
};

/* the sections in the order a name is looked for in them, unless a gate lets them be named */
static const char sections[] = "1:8:2:3:4:5:6:7:9";

/* what is asked for */
enum mode { SHOW, APROPOS, WHATIS, CONTENTS, FILES };

struct shown {
  const char *pager;  /* of -P, or NULL */
  const char *format; /* a page for paper in this one, or NULL for the terminal */
  int         cat;    /* not paged */
  int         synopsis;
};

/* how a compressed page is read */
static const struct {
  const char *suffix, *cmd, *flags;
} packed[] = {
    {".gz", "gzip", "-dc"},
    {".bz2", "bzip2", "-dc"},
    {".xz", "xz", "-dc"},
    {".zst", "zstd", "-dcq"},
};

struct page {
  char *path;
  char *root; /* the directory its .so lines are read from */
  char *name;
  char  sec[16];
};

struct pages {
  struct page *p;
  size_t       n, sz;
};

/* a string which grows as it is written to */
struct text {
  FILE  *f;
  char  *s;
  size_t n;
};

static void
text_open(struct text *t)
{
  t->s = NULL;
  if (!(t->f = open_memstream(&t->s, &t->n)))
    eprintf("open_memstream:");
}

/* what was written so far, as a string */
static char *
text_end(struct text *t)
{
  if (fflush(t->f) || ferror(t->f))
    eprintf("open_memstream:");
  return t->s;
}

static void
text_close(struct text *t)
{
  fclose(t->f);
  free(t->s);
}

static void
usage(void)
{
  eprintf(
      "usage: %s [-k"
#if FEATURE_MAN_WHATIS
      " | -f"
#endif
#if FEATURE_MAN_SOURCE_SEARCH
      " | -K"
#endif
#if FEATURE_MAN_WHERE
      " | -w"
#endif
      "]"
#if FEATURE_MAN_ALL
      " [-a]"
#endif
#if FEATURE_MAN_CAT
      " [-c]"
#endif
#if FEATURE_MAN_SYNOPSIS
      " [-h]"
#endif
#if FEATURE_MAN_PATH
      " [-l] [-M path] [-m path]"
#endif
#if FEATURE_MAN_PAGER
      " [-P pager]"
#endif
#if FEATURE_MAN_SECTION_LIST
      " [-S list]"
#endif
#if FEATURE_MAN_SECTION
      " [-s section]"
#endif
#if FEATURE_MAN_PAPER
      " [-t] [-T format]"
#endif
#if FEATURE_MAN_SECTION
      " [section]"
#endif
      " name ...\n",
      argv0
  );
}

static char *
join(const char *dir, const char *name)
{
  size_t n = strlen(dir) + strlen(name) + 2;
  char  *s = emalloc(n);

  snprintf(s, n, "%s/%s", dir, name);
  return s;
}

/* the entry of packed a file name ends in, or LEN(packed) */
static size_t
packing(const char *name)
{
  size_t i, n = strlen(name);

  for (i = 0; i < LEN(packed); i++) {
    size_t s = strlen(packed[i].suffix);

    if (n > s && !strcmp(name + n - s, packed[i].suffix))
      break;
  }
  return i;
}

static void
add(struct pages *l,
    const char   *root,
    const char   *dir,
    const char   *file,
    const char   *name,
    const char   *sec)
{
  struct page *p;

  if (l->n == l->sz) {
    l->sz = l->sz ? 2 * l->sz : 64;
    l->p  = ereallocarray(l->p, l->sz, sizeof(l->p[0]));
  }
  p       = &l->p[l->n++];
  p->path = join(dir, file);
  p->root = estrdup(root);
  p->name = estrdup(name);
  strlcpy(p->sec, sec, sizeof(p->sec));
}

/* the pages of one directory manN under root: those called name, or all of them */
static void
scan(struct pages *l, const char *root, char digit, const char *name, const char *sec)
{
  char           sub[] = "manN";
  char          *dir;
  DIR           *d;
  struct dirent *e;

  sub[3] = digit;
  dir    = join(root, sub);
  if (!(d = opendir(dir))) {
    if (errno != ENOENT && errno != ENOTDIR)
      weprintf("opendir %s:", dir);
    free(dir);
    return;
  }
  while ((e = readdir(d))) {
    char  *stem = estrdup(e->d_name), *dot;
    size_t i    = packing(stem);

    if (i < LEN(packed))
      stem[strlen(stem) - strlen(packed[i].suffix)] = '\0';
    dot = strrchr(stem, '.');
    if (dot && stem[0] != '.') {
      *dot = '\0';
      if ((!name || !strcmp(stem, name)) && (!sec || !strncmp(dot + 1, sec, strlen(sec))))
        add(l, root, dir, e->d_name, stem, dot + 1);
    }
    free(stem);
  }
  closedir(d);
  free(dir);
}

/* a root and the directories of it for the language, the nearest first */
static size_t
localized(const char *root, char *dirs[3])
{
  static const char *const vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
  const char              *lang   = NULL;
  char                     buf[64];
  size_t                   i, n = 0;

  for (i = 0; i < LEN(vars) && (!lang || !*lang); i++)
    lang = getenv(vars[i]);
  if (lang && *lang && strcmp(lang, "C") && strcmp(lang, "POSIX") && !strchr(lang, '/')) {
    strlcpy(buf, lang, sizeof(buf));
    buf[strcspn(buf, ".@")] = '\0';
    dirs[n++]               = join(root, buf);
    if (strchr(buf, '_')) {
      buf[strcspn(buf, "_")] = '\0';
      dirs[n++]              = join(root, buf);
    }
  }
  dirs[n++] = estrdup(root);
  return n;
}

/* the pages of every root of path: those called name, or all of them, in the order of the
 * sections of list. with a name the first language which has it in a section is the one taken */
static void
find(struct pages *l, const char *path, const char *name, const char *list)
{
  const char *s;

  for (s = list; *s; s += *s != '\0') {
    char        sec[16];
    const char *p = path;
    size_t      k = strcspn(s, ":,");

    snprintf(sec, sizeof(sec), "%.*s", (int)k, s);
    s += k;
    if (*sec < '1' || *sec > '9') {
      if (*sec)
        weprintf("%s is no section\n", sec);
      continue;
    }
    for (;;) {
      size_t len = strcspn(p, ":");
      char  *root, *dirs[3];
      size_t i, n, had = l->n;

      root = len ? estrndup(p, len) : estrdup(MANPATH_DEFAULT);
      n    = localized(root, dirs);
      for (i = 0; i < n; i++) {
        if (l->n == had || !name)
          scan(l, dirs[i], *sec, name, sec[1] ? sec : NULL);
        free(dirs[i]);
      }
      free(root);
      if (!p[len])
        break;
      p += len + 1;
    }
  }
}

/* starts argv with in and out as its standard input and output, in dir when there is one */
static pid_t
start(char *const argv[], int in, int out, const char *dir)
{
  pid_t pid = fork();

  if (pid < 0)
    eprintf("fork:");
  if (!pid) {
    if (in != 0 && (dup2(in, 0) < 0 || close(in)))
      enprintf(126, "dup2:");
    if (out != 1 && (dup2(out, 1) < 0 || close(out)))
      enprintf(126, "dup2:");
    if (dir && chdir(dir))
      enprintf(126, "chdir %s:", dir);
    signal(SIGPIPE, SIG_DFL);
    wexecvp_self(argv[0], argv);
  }
  return pid;
}

/* a pipe whose ends a program started later does not keep */
static void
apipe(int fd[2])
{
  if (pipe(fd) || fcntl(fd[0], F_SETFD, FD_CLOEXEC) || fcntl(fd[1], F_SETFD, FD_CLOEXEC))
    eprintf("pipe:");
}

/* whether the program of pid ended well. one stopped by a reader which left is no failure */
static int
ended(pid_t pid)
{
  int status;

  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR)
      eprintf("waitpid:");
  if (WIFSIGNALED(status))
    return WTERMSIG(status) == SIGPIPE;
  return !WEXITSTATUS(status);
}

/* the source of a page, unpacked. -1 when it cannot be read, which is said */
static int
load(struct text *t, const char *path)
{
  char    buf[BUFSIZ];
  ssize_t n;
  pid_t   pid = 0;
  size_t  i   = packing(path);
  int     fd, p[2];

  if (i < LEN(packed)) {
    char *argv[] = {(char *)packed[i].cmd, (char *)packed[i].flags, (char *)path, NULL};

    apipe(p);
    pid = start(argv, 0, p[1], NULL);
    close(p[1]);
    fd = p[0];
  } else if ((fd = open(path, O_RDONLY)) < 0) {
    weprintf("open %s:", path);
    return -1;
  }
  while ((n = read(fd, buf, sizeof(buf))) > 0)
    fwrite(buf, 1, n, t->f);
  if (n < 0)
    weprintf("read %s:", path);
  close(fd);
  if (pid && !ended(pid)) {
    weprintf("%s cannot be unpacked\n", path);
    return -1;
  }
  return n < 0 ? -1 : 0;
}

/* the line after the one at s, or its end */
static const char *
nextline(const char *s)
{
  s += strcspn(s, "\n");
  return *s ? s + 1 : s;
}

/* whether the line at s is the request req, and where its arguments begin */
static const char *
request(const char *s, const char *req)
{
  size_t n = strlen(req);

  if (*s != '.' && *s != '\'')
    return NULL;
  s += 1 + strspn(s + 1, " \t");
  if (strncmp(s, req, n) || (s[n] && !strchr(" \t\n", s[n])))
    return NULL;
  return s + n + strspn(s + n, " \t");
}

/* whether some line of src is the request req */
static int
uses(const char *src, const char *req)
{
  for (; *src; src = nextline(src))
    if (request(src, req))
      return 1;
  return 0;
}

/* a line of troff input as words: escapes and quotes gone */
static void
plain(FILE *out, const char *s)
{
  for (; *s && *s != '\n'; s++) {
    if (*s == '"')
      continue;
    if (*s != '\\') {
      fputc(*s, out);
      continue;
    }
    if (!*++s || *s == '\n' || *s == '"')
      break;
    if (*s == 'f' || *s == '*') { /* a font or a string, named by 1, ( and 2, or [..] */
      s += s[1] == '(' ? 3 : s[1] == '[' ? strcspn(s + 1, "]\n") + 1 : 1;
      if (!*s || *s == '\n')
        break;
    } else if (*s == '(') {
      if (!s[1] || !s[2])
        break;
      if (!strncmp(s + 1, "em", 2) || !strncmp(s + 1, "en", 2))
        fputc('-', out);
      s += 2;
    } else if (*s == '-' || *s == ' ' || *s == 'e') {
      fputc(*s == 'e' ? '\\' : *s, out);
    }
  }
}

/* the names and the summary of the page, from its NAME section */
static void
summary(FILE *out, const char *src)
{
  const char *s, *a;
  int         in = 0;

  for (s = src; *s; s = nextline(s)) {
    if ((a = request(s, "SH")) || (a = request(s, "Sh"))) {
      if (in)
        break;
      a += *a == '"';
      in = !strncmp(a, "NAME", 4) || !strncmp(a, "Name", 4);
      continue;
    }
    if (!in || !strncmp(s, ".\\\"", 3))
      continue;
    if (*s == '.' || *s == '\'') {
      /* mdoc says .Nm name and .Nd summary, man may set the words with a font macro */
      if (request(s, "Nd"))
        fputs("- ", out);
      a = s + 1 + strspn(s + 1, " \t");
      a += strcspn(a, " \t\n");
      a += strspn(a, " \t");
    } else {
      a = s;
    }
    if (*a && *a != '\n') {
      plain(out, a);
      fputc(' ', out);
    }
  }
}

/* one line of -k, -f and -K: names(section) - summary */
static int
describe(const struct page *p, const regex_t *res, int nres, enum mode mode)
{
  struct text src, words, line;
  char       *s, *dash;
  size_t      n;
  int         i, hit = 0;

  text_open(&src);
  text_open(&words);
  text_open(&line);
  if (!load(&src, p->path) && !request(text_end(&src), "so")) {
    summary(words.f, src.s);
    s = text_end(&words);
    for (n = strlen(s); n && s[n - 1] == ' '; n--)
      s[n - 1] = '\0';
    while ((dash = strstr(s, " ,"))) /* mdoc gives a comma as a word of its own */
      memmove(dash, dash + 1, strlen(dash));
    if ((dash = strstr(s, " - ")))
      *dash = '\0';
    fprintf(line.f, "%s(%s) - %s", dash ? s : p->name, p->sec, dash ? dash + 3 : s);
    text_end(&line);
    for (i = 0; i < nres && !hit; i++)
      hit = !regexec(
          &res[i],
          mode == WHATIS     ? p->name
          : mode == CONTENTS ? src.s
                             : line.s,
          0,
          NULL,
          0
      );
    if (hit)
      puts(line.s);
  }
  text_close(&src);
  text_close(&words);
  text_close(&line);
  return hit;
}

static int
search(const char *path, const char *list, char **words, int n, enum mode mode)
{
  struct pages l   = {0};
  regex_t     *res = ecalloc(n, sizeof(res[0]));
  size_t       i;
  int          w, err, found = 0, exact = mode == WHATIS;

  for (w = 0; w < n; w++) {
    char *re = words[w];

    if (exact) { /* the word itself, whatever it holds */
      size_t      len = strlen(words[w]);
      char       *d;
      const char *s;

      re = d = emalloc(2 * len + 3);
      *d++   = '^';
      for (s = words[w]; *s; s++) {
        if (strchr(".[\\()*+?{|^$", *s))
          *d++ = '\\';
        *d++ = *s;
      }
      strcpy(d, "$");
    }
    err = regcomp(&res[w], re, REG_EXTENDED | REG_NOSUB | REG_NEWLINE | (exact ? 0 : REG_ICASE));
    if (err)
      eprintf("%s is not a regular expression\n", words[w]);
    if (exact)
      free(re);
  }
  find(&l, path, NULL, list);
  for (i = 0; i < l.n; i++)
    found |= describe(&l.p[i], res, n, mode);
  for (w = 0; w < n; w++)
    regfree(&res[w]);
  free(res);
  if (!found)
    weprintf("nothing appropriate\n");
  return !found;
}

/* the columns of a page */
static int
width(void)
{
  int cols = termcolumns(1);

#if FEATURE_MAN_WIDTH
  const char *env = getenv("MANWIDTH");

  if (env && *env)
    return estrtonum(env, 20, 1000);
#endif
  return cols > 22 && cols - 2 < WIDTH_MAX ? cols - 2 : WIDTH_MAX;
}

#if FEATURE_MAN_SYNOPSIS
/* the source with only what comes before its first section and the synopsis, or the name */
static void
synopsis(struct text *out, const char *src)
{
  const char *s, *a, *sh[2] = {NULL, NULL}; /* where NAME and SYNOPSIS begin */

  for (s = src; *s && !request(s, "SH") && !request(s, "Sh"); s = nextline(s))
    ;
  fwrite(src, 1, s - src, out->f);
  for (; *s; s = nextline(s)) {
    if (!(a = request(s, "SH")) && !(a = request(s, "Sh")))
      continue;
    a += *a == '"';
    if (!strncasecmp(a, "NAME", 4))
      sh[0] = s;
    else if (!strncasecmp(a, "SYNOPSIS", 8))
      sh[1] = s;
  }
  if (!(s = sh[1] ? sh[1] : sh[0]))
    return;
  do {
    fwrite(s, 1, nextline(s) - s, out->f);
    s = nextline(s);
  } while (*s && !request(s, "SH") && !request(s, "Sh"));
}
#endif

/* formats a page and hands it to the pager, or to the standard output when that is no terminal */
static int
show(const struct page *p, const struct shown *how)
{
  struct text src, part;
  const char *s, *text;
  size_t      len;
  char        ll[32];
  char       *mdoc[]  = {"mdoc", NULL};
  char       *pic[]   = {"pic", NULL};
  char       *tbl[]   = {"tbl", NULL};
  char       *eqn[]   = {"eqn", "-T", "term", NULL};
  char       *troff[] = {"troff", "-man", "-rQ=0", ll, "-T", "term", NULL};
  char       *dpost[] = {"dpost", "-f", "txt", NULL, NULL, NULL};
  char       *pager[] = {"sh", "-c", NULL, NULL};
  char      **stages[STAGES];
  pid_t       pid[STAGES];
  int         feed[2], link[2], n, i, tty = isatty(1), in, out, ok = 1, macros, paged;

  text_open(&src);
  text_open(&part);
  if (load(&src, p->path))
    goto failed;
  text = text_end(&src);
  len  = src.n;
#if FEATURE_MAN_SYNOPSIS
  if (how->synopsis) {
    synopsis(&part, text);
    text     = text_end(&part);
    len      = part.n;
    troff[2] = "-rQ=1"; /* no heading nor footing */
  }
#endif
  for (s = text; request(s, "\\\"") || request(s, ""); s = nextline(s))
    ;
  macros = request(s, "Dd") != NULL; /* a page in mdoc is rewritten, and may need tables */
  snprintf(ll, sizeof(ll), "-rLL=%dn", width());
  paged = tty && !how->cat && !how->format;
  if (!paged) {
    /* a pager reads backspaces, a terminal takes escapes, and a file or a pipe neither */
    dpost[3] = "-d";
    dpost[4] = tty ? "style=sgr" : "style=none";
  }
  if (how->format) {
    /* paper: the device and the line length are those of the typesetter */
    eqn[1]   = NULL;
    troff[3] = NULL;
    dpost[2] = (char *)how->format;
    dpost[3] = NULL;
  }
  pager[2] = (char *)how->pager;
#if FEATURE_MAN_PAGER
  if (!pager[2])
    pager[2] = getenv("MANPAGER");
#endif
  if (!pager[2] || !*pager[2])
    pager[2] = getenv("PAGER");
  if (!pager[2] || !*pager[2])
    pager[2] = "more";
  n = 0;
  if (macros)
    stages[n++] = mdoc;
  if (uses(text, "PS"))
    stages[n++] = pic;
  if (macros || uses(text, "TS"))
    stages[n++] = tbl;
  if (uses(text, "EQ"))
    stages[n++] = eqn;
  stages[n++] = troff;
  stages[n++] = dpost;
  if (paged)
    stages[n++] = pager;

  fflush(stdout);
  apipe(feed);
  in = feed[0];
  for (i = 0; i < n; i++) {
    out = 1;
    if (i < n - 1) {
      apipe(link);
      out = link[1];
    }
    pid[i] = start(stages[i], in, out, stages[i] == troff ? p->root : NULL);
    close(in);
    if (out != 1)
      close(out);
    in = link[0];
  }
  if (writeall(feed[1], text, len) < 0 && errno != EPIPE)
    weprintf("write:");
  close(feed[1]);
  for (i = 0; i < n; i++)
    ok &= ended(pid[i]) || stages[i] == pager;
  text_close(&src);
  text_close(&part);
  return !ok;

failed:
  text_close(&src);
  text_close(&part);
  return 1;
}

#if FEATURE_MAN_SECTION
/* a section as it may stand before the name: a digit and up to three letters */
static int
issection(const char *s)
{
  return *s >= '1' && *s <= '9' && strlen(s) <= 4;
}
#endif

// ?man man: show manual pages
// ?man arguments: name ...
// ?man Man finds the page of each name, formats it with troff(1) for the terminal
// ?man and pages it. A page in the mdoc macros goes through mdoc(1) first, and
// ?man one with pictures, tables or equations through pic(1), tbl(1) or eqn(1).
// ?man The sections are looked through in the order 1, 8, 2 to 7 and 9, and the
// ?man first page found is shown. A page in the directory of the language of
// ?man LC_MESSAGES is taken before the one which has none.
#if FEATURE_MAN_SECTION
// ?man
// ?man A digit before the names is the section they are looked for in, as with -s.
#endif
#if FEATURE_MAN_PATH
// ?man
// ?man A name holding a slash is the file of a page.
#endif
#if FEATURE_MAN_APROPOS
// ?man
// ?man Run as apropos it is man -k.
#endif
#if FEATURE_MAN_WHATIS
// ?man
// ?man Run as whatis it is man -f.
#endif
#if FEATURE_MAN_PAPER
// ?man ## EXAMPLES
// ?man `man -T pdf ls >ls.pdf`
// ?man : Make a page to print.
#endif
// ?man ## ENVIRONMENT
#if FEATURE_MAN_PATH
// ?man MANPATH
// ?man : The directories of the pages, when -M does not name them. An empty one
// ?man stands for the directory pages are installed in.
#endif
#if FEATURE_MAN_SECTION_LIST
// ?man MANSECT
// ?man : The sections, when neither -S nor a section names them.
#endif
#if FEATURE_MAN_WIDTH
// ?man MANWIDTH
// ?man : The width of the text. Without it the terminal is filled, up to 78 columns.
#endif
#if FEATURE_MAN_PAGER
// ?man MANPAGER
// ?man : The pager, before PAGER.
#endif
// ?man PAGER
// ?man : The pager. Without one it is more(1).
// ?man ## SEE ALSO
// ?man dpost(1), eqn(1), mdoc(1), pic(1), tbl(1), troff(1)
// ?man ## DIAGNOSTICS
// ?man The exit status is 1 when a name has no page, nothing matches, or a page
// ?man cannot be shown.
// ?man ## HISTORY
// ?man Man was part of the first edition of Unix, in 1971.
int
main(int argc, char *argv[])
{
  const char  *path = NULL, *list = NULL, *sec = NULL, *extra = NULL;
  struct shown how   = {0};
  enum mode    mode  = SHOW;
  int          modes = 0, all = 0, files = 0, ret = 0, shown = 0;

#define MODE(m) (mode = (m), modes++)
#if FEATURE_MAN_PATH
  path = getenv("MANPATH");
#endif
#if FEATURE_MAN_SECTION_LIST
  list = getenv("MANSECT");
#endif
  ARGBEGIN
  {
#if FEATURE_MAN_ALL
    // ?man -a: Show every page of a name, in all sections.
    case 'a':
      all = 1;
      break;
#endif
#if FEATURE_MAN_CAT
    // ?man -c: Write the pages to the standard output, without a pager.
    case 'c':
      how.cat = 1;
      break;
#endif
#if FEATURE_MAN_WHATIS
    // ?man -f{what}: Say what each name is, in one line.
    case 'f':
      MODE(WHATIS);
      break;
#endif
#if FEATURE_MAN_SYNOPSIS
    // ?man -h: Show only the synopsis, or the name where there is none.
    case 'h':
      how.synopsis = 1;
      how.cat      = 1;
      break;
#endif
#if FEATURE_MAN_SOURCE_SEARCH
    // ?man -K{what}: List the pages whose source matches one of the regular
    // ?man expressions, whatever its case.
    case 'K':
      MODE(CONTENTS);
      break;
#endif
    // ?man -k{what}: List the pages whose name or summary matches one of the
    // ?man regular expressions, whatever its case.
    case 'k':
      MODE(APROPOS);
      break;
#if FEATURE_MAN_PATH
    // ?man -l: The names are files of pages.
    case 'l':
      files = 1;
      break;
#endif
#if FEATURE_MAN_PATH
    // ?man -M path: Look for pages under these directories, separated by colons.
    case 'M':
      path = EARGF(usage());
      break;
#endif
#if FEATURE_MAN_PATH
    // ?man -m path: Look under these directories before the others.
    case 'm':
      extra = EARGF(usage());
      break;
#endif
#if FEATURE_MAN_PAGER
    // ?man -P pager: Page with this command.
    case 'P':
      how.pager = EARGF(usage());
      break;
#endif
#if FEATURE_MAN_SECTION_LIST
    // ?man -S list: Look in these sections, in this order, separated by colons.
    case 'S':
      list = EARGF(usage());
      break;
#endif
#if FEATURE_MAN_SECTION
    // ?man -s section: Look in this section only.
    case 's':
      sec = EARGF(usage());
      break;
#endif
#if FEATURE_MAN_PAPER
    // ?man -T format: Set one page for paper and write it as pdf or ps. The format
    // ?man txt is the terminal, as usual.
    case 'T':
      how.format = EARGF(usage());
      break;
#endif
#if FEATURE_MAN_PAPER
    // ?man -t: The same as -T ps.
    case 't':
      how.format = "ps";
      break;
#endif
#if FEATURE_MAN_WHERE
    // ?man -w{what}: Print the files of the pages instead of showing them.
    case 'w':
      MODE(FILES);
      break;
#endif
    default:
      usage();
  }
  ARGEND

#if FEATURE_MAN_APROPOS || FEATURE_MAN_WHATIS
  {
    /* the names the searches also go by */
    const char *base = strrchr(argv0, '/');

    base = base ? base + 1 : argv0;
#if FEATURE_MAN_APROPOS
    if (!strcmp(base, "apropos"))
      MODE(APROPOS);
#endif
#if FEATURE_MAN_WHATIS
    if (!strcmp(base, "whatis"))
      MODE(WHATIS);
#endif
  }
#endif
  if (how.format && !strcmp(how.format, "txt"))
    how.format = NULL;
  else if (how.format && strcmp(how.format, "pdf") && strcmp(how.format, "ps"))
    eprintf("%s is no format: pdf, ps or txt\n", how.format);
#undef MODE
  /* what only a page which is shown has a use for is no option of a search */
  if (!argc || modes > 1 || (mode != SHOW && (how.cat || how.pager || how.format))
      || (mode != SHOW && mode != FILES && (all || files)))
    usage();
  if (!path || !*path)
    path = MANPATH_DEFAULT;
  if (extra) {
    size_t n    = strlen(extra) + strlen(path) + 2;
    char  *both = emalloc(n);

    snprintf(both, n, "%s:%s", extra, path);
    path = both;
  }
  if (!list || !*list)
    list = sections;
  signal(SIGPIPE, SIG_IGN); /* a pager left early is no reason to die */
  if (mode != SHOW && mode != FILES)
    return search(path, sec ? sec : list, argv, argc, mode) | fshut(stdout, "<stdout>");
#if FEATURE_MAN_SECTION
  if (!sec && !files && argc > 1 && issection(argv[0])) {
    sec = argv[0];
    argc--;
    argv++;
  }
#endif
  for (; argc; argc--, argv++) {
    struct pages l = {0};
    struct page  file, *p;
    size_t       i, n;
    int          isfile = files;

#if FEATURE_MAN_PATH
    isfile |= strchr(*argv, '/') != NULL;
#endif
    if (isfile) {
      file.path = *argv;
      file.root = NULL;
      p         = &file;
      n         = 1;
    } else {
      find(&l, path, *argv, sec ? sec : list);
      if (!l.n) {
        if (sec)
          weprintf("no page of %s in section %s\n", *argv, sec);
        else
          weprintf("no page of %s\n", *argv);
        ret = 1;
        continue;
      }
      p = l.p;
      n = all ? l.n : 1;
    }
    for (i = 0; i < n; i++) {
      if (mode == FILES) {
        puts(p[i].path);
      } else if (how.format && shown++) {
        /* a pdf or ps file is one document */
        weprintf("%s is left out, -T writes one page\n", p[i].path);
        ret = 1;
      } else {
        ret |= show(&p[i], &how);
      }
    }
  }
  return ret | fshut(stdout, "<stdout>");
}
