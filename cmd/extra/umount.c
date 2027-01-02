/* see LICENSE file for copyright and license details */

#include "source.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "diskutil.h"
#include "filesystem.h"
#include "loopdev.h"
#include "aruu_paths.h"
#include "util.h"

#if FEATURE_UMOUNT_OPTIONS
static int
fsopt_matches(const char *opts_list, const char *opt, size_t optlen)
{
  int match = 1;

  if (optlen >= 2 && opt[0] == 'n' && opt[1] == 'o') {
    match--;
    opt += 2;
    optlen -= 2;
  }

  if (optlen == 0)
    return 0;

  if (match && optlen > 1 && *opt == '+') {
    opt++;
    optlen--;
  }

  while (1) {
    if (strncmp(opts_list, opt, optlen) == 0) {
      const char *after_opt = opts_list + optlen;
      if (*after_opt == '\0' || *after_opt == ',')
        return match;
    }

    opts_list = strchr(opts_list, ',');
    if (!opts_list)
      break;
    opts_list++;
  }

  return !match;
}

static int
fsopts_matches(const char *opts_list, const char *reqopts_list)
{
  const char *comma;
  size_t      len;

  if (!reqopts_list)
    return 1;

  while (1) {
    comma = strchr(reqopts_list, ',');
    if (!comma)
      len = strlen(reqopts_list);
    else
      len = comma - reqopts_list;

    if (len && !fsopt_matches(opts_list, reqopts_list, len))
      return 0;

    if (!comma)
      break;
    reqopts_list = ++comma;
  }

  return 1;
}
#endif

static int
is_device(const struct stat *st)
{
  return S_ISBLK(st->st_mode) || S_ISCHR(st->st_mode);
}

/* for a target that names a device, the folder it was last mounted on. 1 with it in dir, 0 where
 * target is no device or nothing is mounted from it, -1, said, when the mounts cannot be read */
static int
mounted_from(const char *target, char *dir, size_t size)
{
  struct FilesystemMount *mounts;
  struct stat             want, got;
  size_t                  count, i;
  int                     found = 0;

  if (stat(target, &want) < 0 || !is_device(&want))
    return 0;
  if (fs_get_mounts(&mounts, &count) < 0) {
    weprintf("the mounts:");
    return -1;
  }
  for (i = 0; i < count; i++) {
    if (mounts[i].source[0] == '/' && stat(mounts[i].source, &got) == 0 && is_device(&got)
        && got.st_rdev == want.st_rdev) {
      estrlcpy(dir, mounts[i].path, size);
      found = 1;
    }
  }
  fs_free_mounts(mounts, count);
  return found;
}

/* one unmount, and what it leaves unused. 0, or 1 with what failed said */
static int
umount_one(const char *target, int flags)
{
  char dev[PATH_MAX], dir[PATH_MAX];
  int  behind = loopdev_behind(target, dev, sizeof(dev));
  int  ret    = behind < 0;
  int  failed;

  if (blockdev_unmount(target, flags) < 0) {
    /* the kernel takes a folder, so a device is turned into one only once it is refused: an unmount
     * of a folder reads nothing, which matters at shutdown, where the mount table goes away */
    failed = errno;
    if (failed == EINVAL && mounted_from(target, dir, sizeof(dir)) > 0)
      return ret | umount_one(dir, flags);
    errno = failed;
    weprintf("umount %s:", target);
    ret = 1;
  } else if (behind > 0 && !(flags & BLOCKDEV_DETACH) && loopdev_release(dev) < 0) {
    ret = 1;
  }
  return ret;
}

static int
umountall(
    int flags
#if FEATURE_UMOUNT_OPTIONS
    ,
    const char *oflag
#endif
)
{
  struct FilesystemMount *mounts;
  size_t                  count, i;
  int                     ret     = 0;
  char                  **mntdirs = NULL;
  int                     len     = 0;

  if (fs_get_mounts(&mounts, &count) < 0)
    eprintf("the mounts:");
  for (i = 0; i < count; i++) {
    if (strcmp(mounts[i].type, "proc") == 0)
      continue;
#if FEATURE_UMOUNT_OPTIONS
    if (oflag && !fsopts_matches(mounts[i].opts, oflag))
      continue;
#endif
    mntdirs          = erealloc(mntdirs, ++len * sizeof(*mntdirs));
    mntdirs[len - 1] = estrdup(mounts[i].path);
  }
  fs_free_mounts(mounts, count);
  while (--len >= 0) {
    ret |= umount_one(mntdirs[len], flags);
    free(mntdirs[len]);
  }
  free(mntdirs);
  return ret;
}

static void
usage(void)
{
#if FEATURE_UMOUNT_OPTIONS
  weprintf("usage: %s [-lfn] [-O options] target...\n", argv0);
  weprintf("usage: %s -a [-lfn] [-O options]\n", argv0);
#else
  weprintf("usage: %s [-lfn] target...\n", argv0);
  weprintf("usage: %s -a [-lfn]\n", argv0);
#endif
  exit(1);
}

// ?man umount: unmount filesystems
// ?man arguments: target...
// ?man Unmount a filesystem from the directory tree, named by its folder or by its device.
int
main(int argc, char *argv[])
{
  int i;
  int aflag = 0;
  int flags = 0;
  int ret   = 0;
#if FEATURE_UMOUNT_OPTIONS
  char *oflag = NULL;
#endif

  ARGBEGIN
  {
    // ?man -a: Unmount every file system that is mounted.
    case 'a':
      aflag = 1;
      break;
    // ?man -f: Unmount even when the file system does not answer.
    case 'f':
      flags |= BLOCKDEV_FORCE;
      break;
    // ?man -l: Detach the filesystem now, and unmount it when it is no longer busy.
    case 'l':
      flags |= BLOCKDEV_DETACH;
      break;
    // ?man -n: Accepted; no table of mounts is written here.
    case 'n':
      break;
#if FEATURE_UMOUNT_OPTIONS
    // ?man -O options: With -a, unmount only those mounted with these options.
    case 'O':
      oflag = EARGF(usage());
      break;
#endif
    default:
      usage();
  }
  ARGEND;

  if (argc < 1 && aflag == 0)
    usage();

#if FEATURE_UMOUNT_OPTIONS
  if (oflag && aflag == 0)
    usage();
#endif

  if (aflag == 1)
    return umountall(
        flags
#if FEATURE_UMOUNT_OPTIONS
        ,
        oflag
#endif
    );

  for (i = 0; i < argc; i++)
    ret |= umount_one(argv[i], flags);
  return ret;
}
