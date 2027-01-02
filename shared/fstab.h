#ifndef ARUU_FSTAB_H
#define ARUU_FSTAB_H

#include <stdio.h>

/* a line of an fstab, or of the mount table, which has the same form: the
 * four names, and the two numbers the line gives, 0 where it gives none. line
 * is the line of the file the entry came from */
struct FsTabEntry {
  char  *fsname;
  char  *dir;
  char  *type;
  char  *opts;
  int    freq;
  int    passno;
  size_t line;
};

/* the next entry of fp into e: 1, or 0 at the end of the file, or -1 with
 * errno set when the file cannot be read. a line with fewer than four
 * fields, or a number that is not one, is said on stderr and skipped. the
 * names of e are freed by fstab_free before e is filled again */
int  fstab_next(FILE *fp, struct FsTabEntry *e);
void fstab_free(struct FsTabEntry *e);

/* the type of a swap line and the options that leave a line out of -a, or keep
 * it going when a mount fails */
#define FSTAB_TYPE_SWAP  "swap"
#define FSTAB_TYPE_AUTO  "auto"
#define FSTAB_OPT_NOAUTO "noauto"
#define FSTAB_OPT_NOFAIL "nofail"

/* opts has the option name, as itself or as name=value, the way mount options
 * are looked up */
int fstab_has(const char *opts, const char *name);

#endif
