/* an object file being built in memory, little endian on every host */

#ifndef AS_OBJECT_H
#define AS_OBJECT_H

#include "as.h"

struct Out {
  uint8_t *b;
  size_t   n, cap;
};

void   out(struct Out *, const void *, size_t);
void   out_le(struct Out *, uint64_t, int);
void   out_pad(struct Out *, size_t align);
/* appends a string with its zero, returns where it starts */
size_t out_name(struct Out *, const struct Name *);
int    out_write(const struct Out *, FILE *);

/* what a symbol of the object is: a place in a section, or a number */
struct Place {
  const struct Section *section;
  uint64_t              value;
  const struct Symbol  *of; /* whose type and size an alias takes */
  int                   defined;
};
struct Place place(const struct Symbol *);
int          anonymous(const struct Symbol *);

#endif /* AS_OBJECT_H */
