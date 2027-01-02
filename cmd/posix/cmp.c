/* see LICENSE file for copyright and license details */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util.h"

// the most of a file read at once
#define BLOCK (64 * 1024)

// what of an operand is read and not yet compared
struct side {
  int    fd;
  size_t at, end;
  char   buf[BLOCK];
};

static size_t
newlines(const char *p, size_t n)
{
  const char *end = p + n;
  size_t      count;

  for (count = 0; (p = memchr(p, '\n', (size_t)(end - p))); p++)
    count++;
  return count;
}

// how many bytes of s wait to be compared, reading up to size more when none does: 0 at the end, -1
// on an error. it takes what a pipe has rather than wait for all of size, so a difference is said
// as soon as its byte is there
static ssize_t
pending(struct side *s, size_t size)
{
  ssize_t got;

  if (s->at < s->end)
    return (ssize_t)(s->end - s->at);
  while ((got = read(s->fd, s->buf, size)) < 0 && errno == EINTR)
    ;
  if (got > 0) {
    s->at  = 0;
    s->end = (size_t)got;
  }
  return got;
}

static void
usage(void)
{
  enprintf(2, "usage: %s [-l | -s] file1 file2\n", argv0);
}

// ?man cmp: compare two files
// ?man arguments: file1 file2
// ?man Compare two files byte by byte.
int
main(int argc, char *argv[])
{
  static struct side side[2];
  FILE              *fp[2];
  size_t             line = 1, n, i, len, size;
  ssize_t            got[2];
  const char        *x, *y;
  int                ret = 0, lflag = 0, sflag = 0, same = 1;

  ARGBEGIN
  {
    // ?man -l: List every byte which differs, with its position.
    case 'l':
      lflag = 1;
      break;
    // ?man -s: Write nothing; the status alone says whether they differ.
    case 's':
      sflag = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc != 2 || (lflag && sflag))
    usage();

  for (n = 0; n < 2; n++) {
    if (!strcmp(argv[n], "-")) {
      argv[n] = "<stdin>";
      fp[n]   = stdin;
    } else {
      if (!(fp[n] = fopen(argv[n], "r"))) {
        if (!sflag)
          weprintf("fopen %s:", argv[n]);
        return 2;
      }
    }
  }

  // both operands being standard input take its bytes in turn
  size       = fp[0] == fp[1] ? 1 : BLOCK;
  side[0].fd = fileno(fp[0]);
  side[1].fd = fileno(fp[1]);
  for (n = 1;; n += len) {
    for (i = 0; i < 2; i++) {
      if ((got[i] = pending(&side[i], size)) < 0) {
        weprintf("read %s:", argv[i]);
        return 2;
      }
    }
    if (!(len = (size_t)MIN(got[0], got[1])))
      break;
    x = side[0].buf + side[0].at;
    y = side[1].buf + side[1].at;
    side[0].at += len;
    side[1].at += len;
    if (memcmp(x, y, len)) {
      for (i = 0; x[i] == y[i]; i++)
        ;
      if (!lflag) {
        if (!sflag)
          printf(
              "%s %s differ: byte %zu, line %zu\n", argv[0], argv[1], n + i, line + newlines(x, i)
          );
        same = 0;
        break;
      }
      for (; i < len; i++) {
        if (x[i] != y[i]) {
          printf("%zu %o %o\n", n + i, (unsigned char)x[i], (unsigned char)y[i]);
          same = 0;
        }
      }
    }
    if (!sflag)
      line += newlines(x, len);
  }
  // one that ended while the other had more
  if (!len && got[0] != got[1]) {
    if (!sflag)
      weprintf("EOF on %s\n", argv[got[0] > got[1]]);
    same = 0;
  }

  if (!ret)
    ret = !same;
  if (fshut(fp[0], argv[0]) | (fp[0] != fp[1] && fshut(fp[1], argv[1])) | fshut(stdout, "<stdout>"))
    ret = 2;

  return ret;
}
