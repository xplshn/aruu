/* see LICENSE file for copyright and license details */

#include <sys/stat.h>
#include <sys/types.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "filesystem.h"
#include "aruu_paths.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-dqx] target\n", argv0);
}

// ?man mountpoint: check if a directory is a mountpoint
// ?man arguments: target
// ?man Determine if a directory is a mountpoint.
int
main(int argc, char *argv[])
{
  int                     dflag = 0, qflag = 0, xflag = 0;
  int                     ret = 0;
  struct FilesystemMount *mounts;
  size_t                  count, i;
  struct stat             st1, st2;

  ARGBEGIN
  {
    // ?man -d: Print the numbers of the device the mount point is on.
    case 'd':
      dflag = 1;
      break;
    // ?man -q: Write nothing; the status says whether it is a mount point.
    case 'q':
      qflag = 1;
      break;
    // ?man -x: Print the numbers of the block device itself.
    case 'x':
      xflag = 1;
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc < 1)
    usage();

  if (stat(argv[0], &st1) < 0) {
    if (qflag)
      return 1;
    eprintf("stat %s:", argv[0]);
  }

  if (xflag) {
    if (!S_ISBLK(st1.st_mode)) {
      if (qflag)
        return 1;
      eprintf("stat: %s: not a block device\n", argv[0]);
    }
    printf("%u:%u\n", fs_devmajor(st1.st_rdev), fs_devminor(st1.st_rdev));
    return 0;
  }

  if (!S_ISDIR(st1.st_mode)) {
    if (qflag)
      return 1;
    eprintf("stat %s: not a directory\n", argv[0]);
  }

  if (dflag) {
    printf("%u:%u\n", fs_devmajor(st1.st_dev), fs_devminor(st1.st_dev));
    return 0;
  }

  if (fs_get_mounts(&mounts, &count) < 0) {
    if (qflag)
      return 1;
    eprintf("the mounts:");
  }
  for (i = 0; i < count; i++) {
    if (stat(mounts[i].path, &st2) < 0) {
      if (qflag)
        return 1;
      eprintf("stat %s:", mounts[i].path);
    }
    if (st1.st_dev == st2.st_dev && st1.st_ino == st2.st_ino)
      break;
  }
  ret = i == count;
  fs_free_mounts(mounts, count);

  if (!qflag)
    printf("%s %s a mountpoint\n", argv[0], !ret ? "is" : "is not");

  return ret;
}
