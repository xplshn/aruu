/* see LICENSE file for copyright and license details */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../utf.h"

int
fgetrune(Rune *r, FILE *fp)
{
  char buf[UTFmax];
  int  i = 0, n = 0, c;

  // most text is ascii, a byte that is a rune by itself
  if ((c = fgetc(fp)) != EOF && c < Runeself) {
    *r = c;
    return 1;
  }
  while (c != EOF) {
    buf[i++] = c;
    if ((n = charntorune(r, buf, i)) > 0 || i == UTFmax)
      break;
    c = fgetc(fp);
  }
  if (ferror(fp))
    return -1;
  // the byte that broke a sequence starts the next rune
  if (n > 0 && n < i)
    ungetc((unsigned char)buf[--i], fp);
  // a sequence cut short by the end of the stream is one bad rune
  if (i && !n)
    *r = Runeerror;

  return i;
}

int
efgetrune(Rune *r, FILE *fp, const char *file)
{
  int ret;

  if ((ret = fgetrune(r, fp)) < 0) {
    fprintf(stderr, "fgetrune %s: %s\n", file, strerror(errno));
    exit(1);
  }
  return ret;
}
