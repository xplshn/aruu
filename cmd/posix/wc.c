/* see LICENSE file for copyright and license details */

#include <string.h>

#include "utf.h"
#include "util.h"

static int    lflag = 0;
static int    wflag = 0;
static char   cmode = 0;
static size_t tc = 0, tl = 0, tw = 0;
// isspacerune of the ascii runes, asked once
static char blank[Runeself];

static void
output(const char *str, size_t nc, size_t nl, size_t nw)
{
  int first = 1;

  if (lflag) {
    first = 0;
    printf("%zu", nl);
  }
  if (wflag) {
    if (!first)
      putchar(' ');
    first = 0;
    printf("%zu", nw);
  }
  if (cmode) {
    if (!first)
      putchar(' ');
    printf("%zu", nc);
  }
  if (str)
    printf(" %s", str);
  putchar('\n');
}

static void
wc(FILE *fp, const char *str)
{
  int    word = 0, rlen;
  Rune   c;
  size_t nc = 0, nl = 0, nw = 0;

  while ((rlen = efgetrune(&c, fp, str))) {
    nc += (cmode == 'c') ? rlen : (c != Runeerror);
    if (c == '\n')
      nl++;
    if (c < Runeself ? !blank[c] : !isspacerune(c))
      word = 1;
    else if (word) {
      word = 0;
      nw++;
    }
  }
  if (word)
    nw++;
  tc += nc;
  tl += nl;
  tw += nw;
  output(str, nc, nl, nw);
}

static void
usage(void)
{
  eprintf("usage: %s [-c | -m] [-lw] [file ...]\n", argv0);
}

// ?man wc: count lines, words, and bytes
// ?man arguments: file ...
// ?man Display the number of lines, words, and bytes in files.
int
main(int argc, char *argv[])
{
  FILE *fp;
  int   i, many;
  int   ret = 0;

  ARGBEGIN
  {
    // ?man -c: Print count or perform stdout action.
    case 'c':
      cmode = 'c';
      break;
    // ?man -m: Specify mode or limit.
    case 'm':
      cmode = 'm';
      break;
    // ?man -l: List in long format.
    case 'l':
      lflag = 1;
      break;
    // ?man -w: Wait for completion.
    case 'w':
      wflag = 1;
      break;
    default:
      usage();
  }
  ARGEND

  for (i = 0; i < Runeself; i++)
    blank[i] = isspacerune(i);
  if (!lflag && !wflag && !cmode) {
    cmode = 'c';
    lflag = 1;
    wflag = 1;
  }

  if (!argc) {
    wc(stdin, NULL);
  } else {
    for (many = (argc > 1); *argv; argc--, argv++) {
      if (!strcmp(*argv, "-")) {
        *argv = "<stdin>";
        fp    = stdin;
      } else if (!(fp = fopen(*argv, "r"))) {
        weprintf("fopen %s:", *argv);
        ret = 1;
        continue;
      }
      wc(fp, *argv);
      if (fp != stdin && fshut(fp, *argv))
        ret = 1;
    }
    if (many)
      output("total", tc, tl, tw);
  }

  ret |= fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");

  return ret;
}
