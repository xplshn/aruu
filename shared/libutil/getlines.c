/* see LICENSE file for copyright and license details */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../text.h"
#include "../util.h"

void
getlines_raw(FILE *fp, struct linebuf *b)
{
  char   *line = NULL;
  size_t  size = 0;
  ssize_t len;

  while ((len = getline(&line, &size, fp)) > 0) {
    if (++b->nlines > b->capacity) {
      b->capacity += 512;
      b->lines = ereallocarray(b->lines, b->capacity, sizeof(*b->lines));
    }
    b->lines[b->nlines - 1].data = memcpy(emalloc(len + 1), line, len + 1);
    b->lines[b->nlines - 1].len  = len;
  }
  free(line);
}

/* every line ends in a newline, the last one too, so that it sorts as the others do */
void
getlines(FILE *fp, struct linebuf *b)
{
  struct line *last;

  getlines_raw(fp, b);
  if (!b->nlines)
    return;
  last = &b->lines[b->nlines - 1];
  if (last->data[last->len - 1] != '\n') {
    last->data              = erealloc(last->data, last->len + 2);
    last->data[last->len++] = '\n';
    last->data[last->len]   = '\0';
  }
}
