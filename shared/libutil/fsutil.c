/* see LICENSE file for copyright and license details */
/* what every kernel does the same: the space of a filesystem is statvfs, a table of mounts is freed
 * one way, and the two numbers of a device are the macros of the system, or the split of the first
 * unixes when it has none */
#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#if __has_include(<sys/sysmacros.h>)
#include <sys/sysmacros.h>
#endif

int
fs_get_status(const char *path, struct FilesystemStatus *status)
{
  struct statvfs s;

  memset(status, 0, sizeof(*status));
  if (statvfs(path, &s) < 0)
    return -1;
  status->block_size   = s.f_frsize;
  status->total_blocks = s.f_blocks;
  status->free_blocks  = s.f_bfree;
  return 0;
}

void
fs_free_mounts(struct FilesystemMount *mounts, size_t count)
{
  size_t i;

  for (i = 0; i < count; i++) {
    free(mounts[i].source);
    free(mounts[i].type);
    free(mounts[i].path);
    free(mounts[i].opts);
  }
  free(mounts);
}

unsigned int
fs_devmajor(dev_t dev)
{
#if defined(major)
  return major(dev);
#else
  return ((unsigned int)dev >> 8) & 0xff;
#endif
}

unsigned int
fs_devminor(dev_t dev)
{
#if defined(minor)
  return minor(dev);
#else
  return (unsigned int)dev & 0xff;
#endif
}

dev_t
fs_makedev(unsigned int ma, unsigned int mi)
{
#if defined(makedev)
  return makedev(ma, mi);
#else
  return (dev_t)((ma & 0xff) << 8 | (mi & 0xff));
#endif
}
