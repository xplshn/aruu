/* see LICENSE file for copyright and license details */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "util.h"
#include "aruu_paths.h"

/* a template is its last run of X, at least this long, with anything after it */
#define TEMPLATE_MIN_X 3
/* names tried before a directory is taken to hold every one of them */
#define CREATE_TRIES 1000

static void
usage(void)
{
  eprintf("usage: %s [-dqtu] [-p directory] [--tmpdir[=directory]] [template]\n", argv0);
}

/* fills the run of n at at with random letters until a file, or a directory, of that name is made */
static int
create(char *path, size_t at, size_t n, int isdir)
{
  static const char set[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  unsigned char     r[64];
  size_t            i, k;
  int               fd, tries;

  for (tries = 0; tries < CREATE_TRIES; tries++) {
    for (i = 0; i < n; i += k) {
      k = n - i < sizeof(r) ? n - i : sizeof(r);
      if (fill_random(r, k) < 0)
        return -1;
      for (size_t j = 0; j < k; j++)
        path[at + i + j] = set[r[j] % (sizeof(set) - 1)];
    }
    if (isdir) {
      if (!mkdir(path, 0700))
        return 0;
    } else if ((fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600)) >= 0) {
      return close(fd);
    }
    if (errno != EEXIST)
      return -1;
  }
  return -1;
}

// ?man mktemp: create temporary file
// ?man arguments: template
// ?man Create a temporary file or directory safely.
int
main(int argc, char *argv[])
{
  int         dflag = 0, pflag = 0, qflag = 0, tflag = 0, uflag = 0;
  char       *template = "tmp.XXXXXXXXXX", *pdir = NULL, *env, path[PATH_MAX];
  const char *dir, *x, *base;
  size_t      len, at, n;

  ARGBEGIN
  {
    // ?man -d: Make a directory.
    case 'd':
      dflag = 1;
      break;
    // ?man -p dir: The template is relative to dir.
    case 'p':
      pflag = 1;
      pdir  = EARGF(usage());
      break;
    // ?man -q: Do not say why nothing could be made.
    case 'q':
      qflag = 1;
      break;
    // ?man -t: The template is a name in $TMPDIR, the -p directory or the temporary directory.
    case 't':
      tflag = 1;
      break;
    // ?man -u: Remove what was made and only print its name.
    case 'u':
      uflag = 1;
      break;
    // ?man --tmpdir: The template is relative to $TMPDIR or the temporary directory.
    // ?man --tmpdir=dir: The template is relative to dir.
    case '-':
      if (strncmp(argv[0], "-tmpdir", 7) || (argv[0][7] && argv[0][7] != '='))
        usage();
      pflag = 1;
      pdir  = argv[0][7] ? argv[0] + 8 : NULL;
      brk_  = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc > 1)
    usage();
  else if (argc == 1)
    template = argv[0];

  /* -t puts the environment first, -p and --tmpdir what they name */
  env = getenv("TMPDIR");
  if (env && !env[0])
    env = NULL;
  if (pdir && !pdir[0])
    pdir = NULL;
  if (tflag)
    dir = env ? env : pdir ? pdir : ARUU_PATH_TMP;
  else if (pflag)
    dir = pdir ? pdir : env ? env : ARUU_PATH_TMP;
  else if (!argc)
    dir = env ? env : ARUU_PATH_TMP;
  else
    dir = NULL;

  if (tflag && strchr(template, '/'))
    eprintf("%s: a -t template is a name, without a directory\n", template);
  if (dir && template[0] == '/')
    eprintf("%s: a template under a directory cannot be absolute\n", template);

  path[0] = '\0';
  if (dir) {
    len = estrlcpy(path, dir, sizeof(path));
    if (len && path[len - 1] != '/')
      estrlcat(path, "/", sizeof(path));
  }
  estrlcat(path, template, sizeof(path));

  base = strrchr(path, '/');
  base = base ? base + 1 : path;
  x    = strrchr(base, 'X');
  n    = 0;
  if (x)
    for (n = 1; x - n >= base && x[-(ptrdiff_t)n] == 'X'; n++)
      ;
  if (n < TEMPLATE_MIN_X)
    eprintf("%s: a template needs %d X in a row\n", template, TEMPLATE_MIN_X);
  at = (size_t)(x - path) + 1 - n;

  if (create(path, at, n, dflag) < 0) {
    if (!qflag)
      weprintf("create %s:", path);
    return 1;
  }
  if (uflag && (dflag ? rmdir(path) : unlink(path)) < 0)
    eprintf("remove %s:", path);
  puts(path);

  efshut(stdout, "<stdout>");
  return 0;
}
