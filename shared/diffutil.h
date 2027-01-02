/* see LICENSE file for copyright and license details */
#ifndef ARUU_DIFFUTIL_H
#define ARUU_DIFFUTIL_H

#include "text.h"

#include <stddef.h>

struct diffrange {
  size_t from;
  size_t to;
};

struct diffhunk {
  struct diffrange old;
  struct diffrange new;
};

struct diffhunks {
  struct diffhunk *v;
  size_t           n;
};

/* the runs of lines that the two do not share, in order. a line with its newline differs from one
 * without */
void diff_compute(struct diffhunks *, const struct linebuf *old, const struct linebuf *new);
void diff_hunks_free(struct diffhunks *);

#endif
