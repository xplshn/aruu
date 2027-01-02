/* see LICENSE file for copyright and license details */

#include <sys/stat.h>
#include <sys/types.h>

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <search.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "fs.h"
#include "util.h"

static size_t maxdepth = SIZE_MAX;
static size_t blksize  = 512;

static int aflag = 0;
static int sflag = 0;
static int hflag = 0;

struct file {
  dev_t devno;
  ino_t inode;
};

static void
printpath(off_t n, const char *path)
{
  if (hflag)
    printf("%s\t%s\n", humansize(n * blksize), path);
  else
    printf("%jd\t%s\n", (intmax_t)n, path);
}

static off_t
nblks(blkcnt_t blocks)
{
  return (512 * blocks + blksize - 1) / blksize;
}

static int
cmp(const void *p1, const void *p2)
{
  const struct file *f1 = p1, *f2 = p2;

  if (f1->devno > f2->devno)
    return -1;
  if (f1->devno < f2->devno)
    return 1;

  /* f1->devno == f2->devno */
  if (f1->inode < f2->inode)
    return -1;
  if (f1->inode > f2->inode)
    return 1;

  return 0;
}

static int
duplicated(dev_t dev, ino_t ino)
{
  static void  *tree;
  struct file **fpp, *fp, file = {dev, ino};

  if ((fpp = tsearch(&file, &tree, cmp)) == NULL)
    eprintf("%s:", argv0);

  if (*fpp != &file)
    return 1;

  /* new file added */
  fp   = emalloc(sizeof(*fp));
  *fp  = file;
  *fpp = fp;

  return 0;
}

static void
du(int dirfd, const char *path, struct stat *st, void *data, struct recursor *r)
{
  off_t *total = data, subtotal;

  subtotal = nblks(st->st_blocks);
  if (S_ISDIR(st->st_mode)) {
    recurse(dirfd, path, &subtotal, r);
  } else if (r->follow != 'P' || st->st_nlink > 1) {
    if (duplicated(st->st_dev, st->st_ino))
      goto print;
  }

  *total += subtotal;

print:
  if (!r->depth)
    printpath(*total, r->path);
  else if (!sflag && (size_t)r->depth <= maxdepth && (S_ISDIR(st->st_mode) || aflag))
    printpath(subtotal, r->path);
}

static void
usage(void)
{
  eprintf(
      "usage: %s [-a | -s] [-d depth] [-h] [-k] [-H | -L | -P] [-x] "
      "[file ...]\n",
      argv0
  );
}

// ?man du: estimate file space usage
// ?man arguments: file ...
// ?man Display disk space used by files and directories.
int
main(int argc, char *argv[])
{
  struct recursor r     = {.fn = du, .follow = 'P'};
  off_t           n     = 0;
  int             kflag = 0, dflag = 0;
  char           *bsize;

  ARGBEGIN
  {
    // ?man -a: Write a line for every file, not only for directories.
    case 'a':
      aflag = 1;
      break;
    // ?man -d depth: Write totals down to this depth only.
    case 'd':
      dflag    = 1;
      maxdepth = estrtonum(
          EARGF(usage()), 0, MIN((unsigned long long)LLONG_MAX, (unsigned long long)SIZE_MAX)
      );
      break;
    // ?man -h: Write sizes with a unit of powers of 1024.
    case 'h':
      hflag = 1;
      break;
    // ?man -k: Write sizes in units of 1024 bytes.
    case 'k':
      kflag = 1;
      break;
    // ?man -s: Write only the total of each operand.
    case 's':
      sflag = 1;
      break;
    // ?man -x: Stay on the file system of the operand.
    case 'x':
      r.flags |= SAMEDEV;
      break;
    // ?man -H: Follow a link given as an operand.
    case 'H':
    // ?man -L: Follow every link.
    case 'L':
    // ?man -P: Follow no link.
    case 'P':
      r.follow = ARGC();
      break;
    default:
      usage();
  }
  ARGEND

  if ((aflag && sflag) || (dflag && sflag))
    usage();

  /* the bsd form may be a unit alone, as K, which is one of it. a value that cannot be read is said
   * and left */
  bsize = getenv("BLOCKSIZE");
  if (bsize && *bsize) {
    char  number[32];
    off_t n;

    snprintf(number, sizeof(number), "%s%s", isdigit((unsigned char)*bsize) ? "" : "1", bsize);
    if ((n = parseoffset(number)) > 0)
      blksize = n;
  }
  if (kflag)
    blksize = 1024;

  if (!argc) {
    recurse(AT_FDCWD, ".", &n, &r);
  } else {
    for (; *argv; argc--, argv++) {
      n = 0;
      recurse(AT_FDCWD, *argv, &n, &r);
    }
  }

  return fshut(stdout, "<stdout>") || recurse_status;
}
