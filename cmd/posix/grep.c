
#include "config.h"
#include "fs.h"
#include "queue.h"
#include "util.h"

#include <fcntl.h>
#include <fnmatch.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

enum { Match = 0, NoMatch = 1, Error = 2 };

static void addpattern(const char *);
static void addpatternfile(FILE *);
static int  grep(FILE *, const char *);

// true if argv0's own basename is exactly name, ignoring any path prefix
static int
invoked_as(const char *name)
{
  const char *base = strrchr(argv0, '/');
  base             = base ? base + 1 : argv0;
  return strcmp(base, name) == 0;
}

static int Eflag;
static int Fflag;
static int Hflag;
static int eflag;
static int fflag;
static int hflag;
static int rflag;
static int iflag;
static int oflag;
static int sflag;
static int vflag;
static int wflag;
static int xflag;
static int many;
static int mode;
#if FEATURE_GREP_CONTEXT
static long Aflag = 0;
static long Bflag = 0;
/* context was asked for, even as 0 lines: then groups of matches are set apart by group_sep */
static int         cflag;
static const char *group_sep = "--";
#endif
#if FEATURE_GREP_MAX_COUNT
static long mval = -1;
#endif
/* the --include globs: a file is searched when its base name matches one of them, or when there are
 * none */
static char **include;
static int    ninclude, includecap;

struct pattern {
  regex_t preg;
  /* a pattern that only matches itself is looked for as a string, which is far faster than regexec
   */
  int fixed;
  SLIST_ENTRY(pattern) entry;
  char pattern[];
};

static SLIST_HEAD(phead, pattern) phead;

/* the characters that mean more than themselves in a basic and in an extended expression */
static const char basic[]    = ".[*\\^$";
static const char extended[] = ".[*\\^$+?(){}|";

static void
addpattern(const char *pattern)
{
  struct pattern *pnode;
  size_t          patlen;

  patlen = strlen(pattern);

  pnode = enmalloc(Error, sizeof(*pnode) + patlen + 9);
  SLIST_INSERT_HEAD(&phead, pnode, entry);

  if (Fflag || (!xflag && !wflag)) {
    memcpy(pnode->pattern, pattern, patlen + 1);
  } else {
    sprintf(
        pnode->pattern,
        "%s%s%s%s%s",
        xflag ? "^" : "\\<",
        Eflag ? "(" : "\\(",
        pattern,
        Eflag ? ")" : "\\)",
        xflag ? "$" : "\\>"
    );
  }
}

static void
addpatternfile(FILE *fp)
{
  static char  *buf  = NULL;
  static size_t size = 0;
  ssize_t       len  = 0;

  while ((len = getline(&buf, &size, fp)) > 0) {
    if (buf[len - 1] == '\n')
      buf[len - 1] = '\0';
    addpattern(buf);
  }
  if (ferror(fp))
    enprintf(Error, "read error:");
}

/* a nul ends the string strstr and regexec see, so each run of a line between two is matched on its
 * own, and only the first and the last have the start and the end of the line */
static int
run_flags(size_t from, size_t end, size_t n)
{
  return (from ? REG_NOTBOL : 0) | (end < n ? REG_NOTEOL : 0);
}

/* whether pnode matches the run s, and where when pm is given */
static int
runmatch(const struct pattern *pnode, const char *s, int flags, regmatch_t *pm)
{
  const char *hit;

  if (!pnode->fixed)
    return !regexec(&pnode->preg, s, pm ? 1 : 0, pm, flags);
  if (!(hit = (iflag ? strcasestr : strstr)(s, pnode->pattern)))
    return 0;
  /* -x: the run is the whole line and the string is all of it */
  if (xflag && (flags || hit != s || s[strlen(pnode->pattern)]))
    return 0;
  if (pm) {
    pm->rm_so = hit - s;
    pm->rm_eo = pm->rm_so + strlen(pnode->pattern);
  }
  return 1;
}

/* whether the line of n bytes matches any pattern */
static int
linematch(const char *line, size_t n)
{
  struct pattern *pnode;
  size_t          from, end;

  for (from = 0;; from = end + 1) {
    end = from + strlen(line + from);
    SLIST_FOREACH(pnode, &phead, entry)
    {
      if (runmatch(pnode, line + from, run_flags(from, end, n), NULL))
        return 1;
    }
    if (end >= n)
      return 0;
  }
}

// the leftmost longest match of any pattern in the line at or after from, its
// offset and length
static int
firstmatch(const char *line, size_t n, size_t from, size_t *at, size_t *len)
{
  struct pattern *pnode;
  regmatch_t      pm;
  size_t          end, o, l;
  int             found = 0;

  for (;; from = end + 1) {
    end = from + strlen(line + from);
    SLIST_FOREACH(pnode, &phead, entry)
    {
      if (!runmatch(pnode, line + from, run_flags(from, end, n), &pm))
        continue;
      o = from + pm.rm_so;
      l = pm.rm_eo - pm.rm_so;
      if (!found || o < *at || (o == *at && l > *len)) {
        *at   = o;
        *len  = l;
        found = 1;
      }
    }
    if (found || end >= n)
      return found;
  }
}

static void
put_line(const char *line, size_t n)
{
  fwrite(line, 1, n, stdout);
  putchar('\n');
}

#if FEATURE_GREP_CONTEXT
static void
print_line(const char *str, const char *line, size_t n, long line_no, char sep)
{
  if (!hflag && (many || Hflag))
    printf("%s%c", str, sep);
  if (mode == 'n')
    printf("%ld%c", line_no, sep);
  put_line(line, n);
}
#endif

// -o: each match on a line of its own, with the prefix a whole line has
static void
print_matches(const char *str, const char *line, size_t n, long line_no)
{
  size_t from = 0, at, len;

  while (from < n && firstmatch(line, n, from, &at, &len)) {
    if (!len) {
      // an empty match says nothing, step over a character
      from++;
      continue;
    }
    if (!hflag && (many || Hflag))
      printf("%s:", str);
    if (mode == 'n')
      printf("%ld:", line_no);
    put_line(line + at, len);
    from = at + len;
  }
}

static int
grep(FILE *fp, const char *str)
{
  static char  *buf  = NULL;
  static size_t size = 0;
  ssize_t       len  = 0;
  long          c    = 0, n;
  int           match, result = NoMatch;
#if FEATURE_GREP_MAX_COUNT
  long matches = 0;
#endif
#if FEATURE_GREP_CONTEXT
  struct context_line {
    char  *str;
    size_t len;
    long   line_no;
  }     *before_buf  = NULL;
  size_t before_head = 0, before_count = 0, i = 0, idx = 0;
  long   after_left        = 0;
  long   last_printed_line = 0;

  if (Bflag > 0 && !(mode == 'c' || mode == 'l' || mode == 'q'))
    before_buf = ecalloc(Bflag, sizeof(*before_buf));
#endif

  for (n = 1; (len = getline(&buf, &size, fp)) > 0; n++) {
    /* remove the trailing newline if one is present */
    if (buf[len - 1] == '\n')
      buf[--len] = '\0';
    match = linematch(buf, len);
    if (match != vflag) {
      result = Match;
#if FEATURE_GREP_MAX_COUNT
      matches++;
#endif
      switch (mode) {
        case 'c':
          c++;
          break;
        case 'l':
          puts(str);
          goto end;
        case 'q':
          exit(Match);
        default:
#if FEATURE_GREP_CONTEXT
          if (cflag) {
            if (last_printed_line > 0 && n > last_printed_line + 1)
              puts(group_sep);
            for (i = 0; i < before_count; i++) {
              idx = (before_head - before_count + i + Bflag) % Bflag;
              print_line(
                  str, before_buf[idx].str, before_buf[idx].len, before_buf[idx].line_no, '-'
              );
              free(before_buf[idx].str);
              before_buf[idx].str = NULL;
            }
            before_count = 0;
            before_head  = 0;
            print_line(str, buf, len, n, ':');
            after_left        = Aflag;
            last_printed_line = n;
          } else {
#endif
            if (oflag && !vflag) {
              print_matches(str, buf, len, n);
              break;
            }
            if (!hflag && (many || Hflag))
              printf("%s:", str);
            if (mode == 'n')
              printf("%ld:", n);
            put_line(buf, len);
#if FEATURE_GREP_CONTEXT
          }
#endif
          break;
      }
#if FEATURE_GREP_MAX_COUNT
      if (mval >= 0 && matches >= mval)
        goto end;
#endif
    }
#if FEATURE_GREP_CONTEXT
    else if (cflag) {
      if (mode != 'c' && mode != 'l' && mode != 'q') {
        if (after_left > 0) {
          print_line(str, buf, len, n, '-');
          after_left--;
          last_printed_line = n;
        }
        if (Bflag > 0) {
          if (before_count == (size_t)Bflag)
            free(before_buf[before_head].str);
          before_buf[before_head].str     = emalloc(len + 1);
          before_buf[before_head].len     = len;
          before_buf[before_head].line_no = n;
          memcpy(before_buf[before_head].str, buf, len + 1);
          before_head = (before_head + 1) % Bflag;
          if (before_count < (size_t)Bflag)
            before_count++;
        }
      }
    }
#endif
  }
  if (mode == 'c') {
    if (Hflag || (many && !hflag))
      printf("%s:", str);
    printf("%ld\n", c);
  }
end:
#if FEATURE_GREP_CONTEXT
  if (before_buf) {
    for (i = 0; i < (size_t)Bflag; i++)
      free(before_buf[i].str);
    free(before_buf);
  }
#endif
  if (ferror(fp)) {
    weprintf("%s: read error:", str);
    result = Error;
  }
  return result;
}

static void
usage(void)
{
  enprintf(
      Error,
      "usage: %s [-EFHchilnoqsvwx]"
#if FEATURE_GREP_RECURSIVE
      " [-r] [--include=GLOB]"
#endif
#if FEATURE_GREP_CONTEXT
      " [-A num] [-B num] [-C num] [--group-separator=SEP]"
#endif
#if FEATURE_GREP_MAX_COUNT
      " [-m num]"
#endif
      " [-e pattern] [-f file] [pattern] [file ...]\n",
      argv0
  );
}

/* what one opened file adds to the answer of the whole run */
static void
search(FILE *fp, const char *name, int *match)
{
  int m = grep(fp, name);

  if (m == Error || (*match != Error && m == Match))
    *match = m;
  if (fp != stdin && fshut(fp, name))
    *match = Error;
}

// a file is searched when its base name matches one --include glob, or when there is none
static int
included(const char *path)
{
  const char *base = strrchr(path, '/');
  int         i;

  base = base ? base + 1 : path;
  if (!ninclude)
    return 1;
  for (i = 0; i < ninclude; i++)
    if (fnmatch(include[i], base, 0) == 0)
      return 1;
  return 0;
}

#if FEATURE_GREP_RECURSIVE
// a link and what is not a file, found below a directory, is not read: a fifo or a device would not
// end
static void
searchtree(int dirfd, const char *name, struct stat *st, void *data, struct recursor *r)
{
  FILE *fp = NULL;
  int   fd;

  if (S_ISDIR(st->st_mode)) {
    recurse(dirfd, name, data, r);
  } else if (S_ISREG(st->st_mode) && included(name)) {
    if ((fd = openat(dirfd, name, O_RDONLY | O_CLOEXEC)) < 0 || !(fp = fdopen(fd, "r"))) {
      if (!sflag)
        weprintf("open %s:", r->path);
      if (fd >= 0)
        close(fd);
      *(int *)data = Error;
      return;
    }
    search(fp, r->path, data);
  }
}
#endif

// a cluster of options takes a value after it when its first value letter is its last character:
// the value is then the next word, as ARGBEGIN reads it
static int
takes_value(const char *a)
{
  const char *p;

  for (p = a + 1; *p; p++)
    if (strchr("ABCmef", *p))
      return p[1] == '\0';
  return 0;
}

// the options come before the operands, as the kernel's checks write them after the pattern: the
// options are moved in front of the operands with the values they take, and a "--" is kept so that
// a file named -x is an operand. POSIX asks for the options first, and grep keeps the order the
// operands had
static char **
options_first(int *argc, char **argv)
{
  char **out = ereallocarray(NULL, (size_t)*argc + 2, sizeof *out);
  char **ops = ereallocarray(NULL, (size_t)*argc + 1, sizeof *ops);
  int    n = 0, nops = 0, end = 0, i;

  out[n++] = argv[0];
  for (i = 1; i < *argc; i++) {
    char *a = argv[i];

    if (!end && strcmp(a, "--") == 0)
      end = 1;
    else if (end || a[0] != '-' || a[1] == '\0')
      ops[nops++] = a;
    else {
      out[n++] = a;
      if (takes_value(a) && i + 1 < *argc)
        out[n++] = argv[++i];
    }
  }
  if (end)
    out[n++] = "--";
  for (i = 0; i < nops; i++)
    out[n++] = ops[i];
  out[n] = NULL;
  free(ops);
  *argc = n;
  return out;
}

// ?man grep: search files for a pattern
// ?man arguments: pattern [file ...]
// ?man Grep searches the named input files for lines matching the given pattern
// ?man if no files are named, or a file is -, standard input is searched
// ?man by default, matching lines are written to standard output.
int
main(int argc, char *argv[])
{
  struct pattern *pnode;
  int             flags = REG_NOSUB, match = NoMatch;
  FILE           *fp;
  char           *arg;

  SLIST_INIT(&phead);
  argv0 = argv[0];

  // egrep/fgrep: legacy invocation names many upstream scripts still
  // assume exist as their own commands rather than as grep -E/-F
  if (invoked_as("egrep")) {
    Eflag = 1;
    flags |= REG_EXTENDED;
  } else if (invoked_as("fgrep")) {
    Fflag = 1;
  }

  argv = options_first(&argc, argv);
  ARGBEGIN
  {
#if FEATURE_GREP_CONTEXT
    // ?man -A num: Print num lines of trailing context after each match.
    case 'A':
      Aflag = estrtonum(EARGF(usage()), 0, LONG_MAX);
      cflag = 1;
      break;
    // ?man -B num: Print num lines of leading context before each match.
    case 'B':
      Bflag = estrtonum(EARGF(usage()), 0, LONG_MAX);
      cflag = 1;
      break;
    // ?man -C num: Print num lines of context before and after each match.
    case 'C':
      Aflag = Bflag = estrtonum(EARGF(usage()), 0, LONG_MAX);
      cflag         = 1;
      break;
    // ?man -num: Same as -C num.
    ARGNUM:
      Aflag = Bflag = ARGNUMF();
      cflag         = 1;
      break;
#endif
    // ?man --include glob: Search only the files whose base name matches GLOB, in each tree and named on the
    // ?man command line; the option may be given more than once, and a file matching any of them is searched.
    // ?man --group-separator sep: Write SEP instead of -- between groups of lines given by context.
    case '-':
      if (!strncmp(argv[0] + 1, "include=", 8) && argv[0][9] != '\0') {
        if (ninclude == includecap) {
          includecap = includecap ? includecap * 2 : 4;
          include    = ereallocarray(include, includecap, sizeof *include);
        }
        include[ninclude++] = argv[0] + 9;
      } else if (!strncmp(argv[0] + 1, "group-separator=", 16)) {
#if FEATURE_GREP_CONTEXT
        group_sep = argv[0] + 17;
#else
        usage();
#endif
      } else {
        usage();
      }
      brk_ = 1;
      break;
#if FEATURE_GREP_MAX_COUNT
    // ?man -m num: Stop reading a file after num matching lines.
    case 'm':
      mval = estrtonum(EARGF(usage()), 0, LONG_MAX);
      break;
#endif
#if FEATURE_GREP_RECURSIVE
    // ?man -r: Search every file below each directory named, or below the current one when none is.
    case 'r':
      rflag = 1;
      break;
#endif
    case 'E':
      // ?man -E: Interpret pattern as an extended regular expression.
      Eflag = 1;
      Fflag = 0;
      flags |= REG_EXTENDED;
      break;
    case 'F':
      // ?man -F: Interpret pattern as a list of fixed strings separated by newlines.
      Fflag = 1;
      Eflag = 0;
      flags &= ~REG_EXTENDED;
      break;
    case 'H':
      // ?man -H: Always print the file name with matching lines.
      Hflag = 1;
      hflag = 0;
      break;
    // ?man -e file: Specify a pattern to match; may be given multiple times.
    case 'e':
      arg = EARGF(usage());
      if (!(fp = fmemopen(arg, strlen(arg) + 1, "r")))
        eprintf("fmemopen:");
      addpatternfile(fp);
      efshut(fp, arg);
      eflag = 1;
      break;
    // ?man -f file: Read patterns from file, one per line.
    case 'f':
      arg = EARGF(usage());
      fp  = fopen(arg, "r");
      if (!fp)
        enprintf(Error, "fopen %s:", arg);
      addpatternfile(fp);
      efshut(fp, arg);
      fflag = 1;
      break;
    case 'h':
      // ?man -h: Never print file names with matching lines.
      hflag = 1;
      Hflag = 0;
      break;
    case 'c':
      // ?man -c: Print only a count of matching lines per file.
      /* FALLTHROUGH */
    case 'l':
      // ?man -l: Print only the names of files with at least one matching line.
      /* FALLTHROUGH */
    case 'n':
      // ?man -n: Prefix each matching line with its line number within its file.
      /* FALLTHROUGH */
    case 'q':
      // ?man -q: Quiet mode; exit immediately with status 0 on first match and write nothing.
      mode = ARGC();
      break;
    case 'i':
      // ?man -i: Perform case-insensitive matching.
      flags |= REG_ICASE;
      iflag = 1;
      break;
    case 'o':
      // ?man -o: Print only the matching parts of a line, each on a line of its own.
      oflag = 1;
      flags &= ~REG_NOSUB;
      break;
    case 's':
      // ?man -s: Suppress error messages about nonexistent or unreadable files.
      sflag = 1;
      break;
    case 'v':
      // ?man -v: Invert the sense of matching to select non-matching lines.
      vflag = 1;
      break;
    case 'w':
      // ?man -w: Match only whole words.
      wflag = 1;
      break;
    case 'x':
      // ?man -x: Match only whole lines.
      xflag = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc == 0 && !eflag && !fflag)
    usage(); /* no pattern */

  /* just add literal pattern to list */
  if (!eflag && !fflag) {
    if (!(fp = fmemopen(argv[0], strlen(argv[0]) + 1, "r")))
      eprintf("fmemopen:");
    addpatternfile(fp);
    efshut(fp, argv[0]);
    argc--;
    argv++;
  }

  /* compile the patterns that are not looked for as strings, once every option is known */
  SLIST_FOREACH(pnode, &phead, entry)
  {
    pnode->fixed =
        Fflag || (!iflag && !wflag && !xflag && !strpbrk(pnode->pattern, Eflag ? extended : basic));
    if (!pnode->fixed)
      enregcomp(Error, &pnode->preg, pnode->pattern, flags);
  }
  many = (argc > 1) || rflag;
#if FEATURE_GREP_RECURSIVE
  if (rflag) {
    static char     dot[]  = ".";
    static char    *here[] = {dot, NULL};
    struct recursor walker = {.fn = searchtree, .follow = 'H'};

    if (argc == 0) {
      argv = here;
      argc = 1;
    }
    for (; *argv; argc--, argv++) {
      struct stat st;

      if (strcmp(*argv, "-") && !stat(*argv, &st) && S_ISDIR(st.st_mode)) {
        walker.flags = sflag ? SILENT : 0;
        recurse(AT_FDCWD, *argv, &match, &walker);
      } else if (!strcmp(*argv, "-")) {
        search(stdin, "<stdin>", &match);
      } else if (!included(*argv)) {
        continue;
      } else if ((fp = fopen(*argv, "r"))) {
        search(fp, *argv, &match);
      } else {
        if (!sflag)
          weprintf("fopen %s:", *argv);
        match = Error;
      }
    }
    if (recurse_status)
      match = Error;
  } else
#endif
      if (argc == 0) {
    match = grep(stdin, "<stdin>");
  } else {
    for (; *argv; argc--, argv++) {
      if (!strcmp(*argv, "-")) {
        *argv = "<stdin>";
        fp    = stdin;
      } else if (!included(*argv)) {
        continue;
      } else if (!(fp = fopen(*argv, "r"))) {
        if (!sflag)
          weprintf("fopen %s:", *argv);
        match = Error;
        continue;
      }
      search(fp, *argv, &match);
    }
  }

  if (fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>"))
    match = Error;

  // ?man
  // ?man ## DIAGNOSTICS
  // ?man
  // ?man 0
  // ?man : One or more lines matched in at least one file.
  // ?man
  // ?man 1
  // ?man : No lines matched in any file.
  // ?man
  // ?man 2
  // ?man : An error occurred.
  // ?man
  // ?man ## SEE ALSO
  // ?man
  // ?man sed(1), awk(1)
  // ?man

  return match;
}
