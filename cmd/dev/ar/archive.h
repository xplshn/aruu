/* the archive ar makes, read and written, for it and for objcopy. both say
 * what is wrong and end the program */

#ifndef ARUU_DEV_AR_ARCHIVE_H
#define ARUU_DEV_AR_ARCHIVE_H

#include <stddef.h>
#include <stdint.h>

#define MAGIC     "!<arch>\n"
#define THIN      "!<thin>\n"
#define MAGIC_LEN 8
#define HDR_END   "`\n"

struct Header {
  char name[16];
  char date[12];
  char uid[6];
  char gid[6];
  char mode[8];
  char size[10];
  char end[2];
};

struct Member {
  /* in a thin archive the path of the file from here */
  char                *name;
  const unsigned char *data; /* null until needed in a thin archive */
  uint64_t             size;
  const struct Header *hdr; /* null when new */
  uint64_t             at;  /* where its header is written */
};

struct Archive {
  struct Member *v;
  size_t         n, cap;
  int            thin;
};

const char    *ar_base_name(const char *path);
unsigned char *ar_read_file(const char *path, uint64_t *size);
uint64_t       ar_decimal(const char *field, size_t n);
void           ar_insert(struct Archive *, size_t at, struct Member);
/* reads the archive at path, returns 0 when there is none */
int  ar_load(struct Archive *, const char *path);
/* the bytes of a member of a thin archive, from its file */
void ar_fill(struct Member *);
/* written aside and moved over the old one, with a symbol index when indexed */
void ar_save(struct Archive *, const char *path, int indexed);

#endif /* ARUU_DEV_AR_ARCHIVE_H */
