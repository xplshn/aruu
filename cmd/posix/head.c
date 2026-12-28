/* see LICENSE file for copyright and license details */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "util.h"

static void
head(FILE *fp, const char *fname, size_t n)
{
  char   *buf = NULL;
  size_t  i = 0, size = 0;
  ssize_t len;

  while (i < n && (len = getline(&buf, &size, fp)) > 0) {
    fwrite(buf, 1, len, stdout);
    i += (len && (buf[len - 1] == '\n'));
  }
  free(buf);
  if (ferror(fp))
    eprintf("getline %s:", fname);
}

static void
head_bytes(FILE *fp, const char *fname, size_t n)
{
  char   buf[BUFSIZ];
  size_t len;

  while (n && (len = fread(buf, 1, MIN(n, sizeof(buf)), fp)) > 0) {
    fwrite(buf, 1, len, stdout);
    n -= len;
  }
  if (ferror(fp))
    eprintf("fread %s:", fname);
}

#if FEATURE_HEAD_NEGATIVE
// not posix, -n -N: everything but the last n lines. a line is held
// back until n others came after it
static void
head_but(FILE *fp, const char *fname, size_t n)
{
  char   *buf = NULL, **held = NULL;
  size_t  i, size = 0, nheld = 0, at = 0;
  ssize_t len;

  while ((len = getline(&buf, &size, fp)) > 0) {
    if (nheld < n) {
      held          = ereallocarray(held, nheld + 1, sizeof(*held));
      held[nheld++] = estrdup(buf);
      continue;
    }
    fputs(held[at], stdout);
    free(held[at]);
    held[at] = estrdup(buf);
    at       = (at + 1) % n;
  }
  for (i = 0; i < nheld; i++)
    free(held[i]);
  free(held);
  free(buf);
  if (ferror(fp))
    eprintf("getline %s:", fname);
}
#endif

static void
usage(void)
{
  eprintf("usage: %s [-num | -n num | -c num] [file ...]\n", argv0);
}

// ?man head: output first part of files
// ?man arguments: file ...
// ?man print the first lines or bytes of files
int
main(int argc, char *argv[])
{
  size_t n = 10;
  FILE  *fp;
  int    ret = 0, newline = 0, many = 0;
  // what is printed of each file, the last of -n and -c wins
  void (*part)(FILE *, const char *, size_t) = head;
#if FEATURE_HEAD_NEGATIVE
  char *arg;
#endif

  ARGBEGIN
  {
    // ?man -c:num: print the first num bytes
    case 'c':
      part = head_bytes;
      n    = estrtonum(
          EARGF(usage()), 0, MIN((unsigned long long)LLONG_MAX, (unsigned long long)SIZE_MAX)
      );
      break;
    // ?man -n:num: print the first num lines
    case 'n':
#if FEATURE_HEAD_NEGATIVE
      arg  = EARGF(usage());
      part = arg[0] == '-' && arg[1] ? head_but : head;
      n    = estrtonum(
          arg + (part == head_but),
          0,
          MIN((unsigned long long)LLONG_MAX, (unsigned long long)SIZE_MAX)
      );
#else
      part = head;
      n    = estrtonum(
          EARGF(usage()), 0, MIN((unsigned long long)LLONG_MAX, (unsigned long long)SIZE_MAX)
      );
#endif
      break;
    // ?man ARGNUM: specify RGNUM option
    ARGNUM:
      part = head;
      n    = ARGNUMF();
      break;
    default:
      usage();
  }
  ARGEND

#if FEATURE_HEAD_NEGATIVE
  // dropping none is printing all
  if (part == head_but && !n) {
    part = head;
    n    = SIZE_MAX;
  }
#endif

  if (!argc) {
    part(stdin, "<stdin>", n);
  } else {
    many = argc > 1;
    for (newline = 0; *argv; argc--, argv++) {
      if (!strcmp(*argv, "-")) {
        *argv = "<stdin>";
        fp    = stdin;
      } else if (!(fp = fopen(*argv, "r"))) {
        weprintf("fopen %s:", *argv);
        ret = 1;
        continue;
      }
      if (many) {
        if (newline)
          putchar('\n');
        printf("==> %s <==\n", *argv);
      }
      newline = 1;
      part(fp, *argv, n);
      if (fp != stdin && fshut(fp, *argv))
        ret = 1;
    }
  }

  ret |= fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");

  return ret;
}
