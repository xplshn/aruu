/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"

#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <sys/disklabel.h>
#include <sys/dkio.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <ufs/ufs/ufsmount.h>

void
blockdev_sys_size(struct BlockDev *dev)
{
  struct disklabel dl;

  if (ioctl(dev->fd, DIOCGDINFO, &dl) >= 0) {
    dev->size     = (uint64_t)dl.d_secsize * dl.d_secperunit;
    dev->sec_size = dl.d_secsize;
  }
}

void
blockdev_sys_reread(struct BlockDev *dev)
{
  (void)dev;
}

struct BlockDevInfo *
blockdev_get_list(void)
{
  return blockdev_probe_list();
}

/* the filesystem type this backend mounts, and the argument structure it takes */
#define NBSD_FS_FFS "ffs"

/* the flags mount(2) takes here, one for one. MNT_UPDATE is a remount: NetBSD replaces the updatable flags with the
 * ones given, so a remount is given the whole state of the mount, as mount.c builds it */
static const struct {
  int bit;
  int mnt;
} mountflags[] = {
    {BLOCKDEV_RDONLY,  MNT_RDONLY     },
    {BLOCKDEV_NOSUID,  MNT_NOSUID     },
    {BLOCKDEV_NODEV,   MNT_NODEV      },
    {BLOCKDEV_NOEXEC,  MNT_NOEXEC     },
    {BLOCKDEV_NOATIME, MNT_NOATIME    },
    {BLOCKDEV_SYNC,    MNT_SYNCHRONOUS},
    {BLOCKDEV_REMOUNT, MNT_UPDATE     },
};

/* only ffs is mounted: the other types take argument structures this backend does not have, and a bind takes its
 * own, so each of those is EINVAL and nothing is done. NetBSD takes no filesystem options as text, so data is too */
int
blockdev_mount(const char *dev, const char *dir, const char *fstype, int flags, const char *data)
{
  struct ufs_args args;
  int             mf = 0, known = 0;
  size_t          i;

  for (i = 0; i < sizeof(mountflags) / sizeof(mountflags[0]); i++) {
    known |= mountflags[i].bit;
    if (flags & mountflags[i].bit)
      mf |= mountflags[i].mnt;
  }
  if ((flags & ~known) || !fstype || strcmp(fstype, NBSD_FS_FFS) != 0 || (data && *data)) {
    errno = EINVAL;
    return -1;
  }
  args.fspec = (char *)dev;
  return mount(NBSD_FS_FFS, dir, mf, &args, sizeof(args));
}

/* force is the only unmount flag NetBSD has: detach is not one, so it is EINVAL */
int
blockdev_unmount(const char *dir, int flags)
{
  if (flags & ~BLOCKDEV_FORCE) {
    errno = EINVAL;
    return -1;
  }
  return unmount(dir, flags & BLOCKDEV_FORCE ? MNT_FORCE : 0);
}

int
blockdev_poweroff(const char *disk)
{
  (void)disk;
  errno = ENOSYS;
  return -1;
}
