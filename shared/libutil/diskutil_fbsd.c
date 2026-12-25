/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"
#include "../util.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/uio.h>

#include <unistd.h>

void
blockdev_sys_size(struct BlockDev *dev)
{
  off_t        size_bytes = 0;
  unsigned int sec_size   = 0;

  if (ioctl(dev->fd, DIOCGMEDIASIZE, &size_bytes) >= 0)
    dev->size = size_bytes;
  if (ioctl(dev->fd, DIOCGSECTORSIZE, &sec_size) >= 0)
    dev->sec_size = sec_size;
}

void
blockdev_sys_reread(struct BlockDev *dev)
{
  (void)dev;
}

struct BlockDevInfo *
blockdev_get_list(void)
{
  char                 disks[1024];
  char                 devpath[128];
  char                *tok;
  char                *ptr;
  struct BlockDevInfo *head = NULL;
  struct BlockDevInfo *tail = NULL;
  struct BlockDevInfo *info;
  struct BlockDevInfo *part;
  struct BlockDevInfo *p;
  struct BlockDev      dev;
  DIR                 *dir;
  struct dirent       *de;
  size_t               disk_len;
  size_t               len;
  struct statfs       *mntbuf;
  int                  mntsize;
  int                  i;

  len = sizeof(disks);
  if (sysctlbyname("kern.disks", disks, &len, NULL, 0) < 0)
    return NULL;

  ptr = disks;
  while ((tok = strsep(&ptr, " \t")) != NULL) {
    if (!*tok)
      continue;

    info = ecalloc(1, sizeof(*info));

    strlcpy(info->name, tok, sizeof(info->name));
    snprintf(info->path, sizeof(info->path), "%s/%s", ARUU_PATH_DEV, tok);
    strlcpy(info->type, "disk", sizeof(info->type));

    snprintf(devpath, sizeof(devpath), "%s/%s", ARUU_PATH_DEV, tok);
    if (blockdev_open(&dev, devpath, 0) == 0) {
      info->size = dev.size;
      blockdev_close(&dev);
    }

    dir = opendir(ARUU_PATH_DEV);
    if (dir) {
      disk_len = strlen(tok);
      while ((de = readdir(dir)) != NULL) {
        if (strncmp(de->d_name, tok, disk_len) == 0) {
          char c = de->d_name[disk_len];
          if (c == 's' || c == 'p') {
            part = ecalloc(1, sizeof(*part));
            strlcpy(part->name, de->d_name, sizeof(part->name));
            snprintf(part->path, sizeof(part->path), "%s/%s", ARUU_PATH_DEV, de->d_name);
            strlcpy(part->type, "part", sizeof(part->type));
            snprintf(devpath, sizeof(devpath), "%s/%s", ARUU_PATH_DEV, de->d_name);
            if (blockdev_open(&dev, devpath, 0) == 0) {
              part->size = dev.size;
              blockdev_close(&dev);
            }
            p = info->parts;
            if (!p) {
              info->parts = part;
            } else {
              while (p->next)
                p = p->next;
              p->next = part;
            }
          }
        }
      }
      closedir(dir);
    }

    if (!head) {
      head = info;
    } else {
      tail->next = info;
    }
    tail = info;
  }

  mntsize = getmntinfo(&mntbuf, MNT_NOWAIT);
  for (i = 0; i < mntsize; i++) {
    char  *frompath = mntbuf[i].f_mntfromname;
    char  *devname  = frompath;
    size_t dev_len  = strlen(ARUU_PATH_DEV);
    if (strncmp(frompath, ARUU_PATH_DEV, dev_len) == 0 && frompath[dev_len] == '/')
      devname = frompath + dev_len + 1;
    struct BlockDevInfo *curr;
    for (curr = head; curr; curr = curr->next) {
      if (strcmp(curr->name, devname) == 0) {
        strlcpy(curr->mountpoint, mntbuf[i].f_mntonname, sizeof(curr->mountpoint));
        strlcpy(curr->fstype, mntbuf[i].f_fstypename, sizeof(curr->fstype));
      }
      struct BlockDevInfo *part;
      for (part = curr->parts; part; part = part->next) {
        if (strcmp(part->name, devname) == 0) {
          strlcpy(part->mountpoint, mntbuf[i].f_mntonname, sizeof(part->mountpoint));
          strlcpy(part->fstype, mntbuf[i].f_fstypename, sizeof(part->fstype));
        }
      }
    }
  }

  return head;
}

/* a name and its value for nmount, a NULL value for a bare option such as ro */
static void
iov_pair(struct iovec *iov, size_t *n, const char *name, const char *value)
{
  iov[*n].iov_base = (void *)name;
  iov[*n].iov_len  = strlen(name) + 1;
  (*n)++;
  iov[*n].iov_base = (void *)value;
  iov[*n].iov_len  = value ? strlen(value) + 1 : 0;
  (*n)++;
}

/* the flags nmount gives here, and the pairs it takes beside the options: the
 * fstype, fspath, from and update names, and the names of the switches below.
 * nodev is not one of them: FreeBSD has no flag for it, so it is EINVAL */
#define FBSD_MOUNT_FLAGS \
  (BLOCKDEV_RDONLY | BLOCKDEV_NOSUID | BLOCKDEV_NOEXEC | BLOCKDEV_NOATIME | BLOCKDEV_SYNC | BLOCKDEV_REMOUNT | BLOCKDEV_BIND)
#define FBSD_FIXED_PAIRS 10

/* a set flag is named by on. a remount names off for a flag the mount has now, which the kernel takes as the
 * negative of the option: a remount names nothing the mount lacks, since a filesystem may refuse an option it
 * cannot have, such as atime on tmpfs */
static const struct {
  int         bit;
  unsigned    mnt;
  const char *on, *off;
} fbsd_switch[] = {
    {BLOCKDEV_RDONLY,  MNT_RDONLY,      "ro",      "rw"   },
    {BLOCKDEV_NOSUID,  MNT_NOSUID,      "nosuid",  "suid" },
    {BLOCKDEV_NOEXEC,  MNT_NOEXEC,      "noexec",  "exec" },
    {BLOCKDEV_NOATIME, MNT_NOATIME,     "noatime", "atime"},
    {BLOCKDEV_SYNC,    MNT_SYNCHRONOUS, "sync",    "async"},
};

/* the flags of the mount at dir now, from the mount table; -1 with errno when it is not mounted or the table cannot be read */
static int
mountedflags(const char *dir, unsigned long long *flags)
{
  struct statfs *mp;
  int            n, i;

  if ((n = getmntinfo(&mp, MNT_NOWAIT)) <= 0)
    return -1;
  for (i = 0; i < n; i++) {
    if (strcmp(mp[i].f_mntonname, dir) == 0) {
      *flags = mp[i].f_flags;
      return 0;
    }
  }
  errno = EINVAL;
  return -1;
}

/* a filesystem is named as the probe of a device and the fstab name it: the ones this kernel names otherwise */
static const struct {
  const char *name, *kernel;
} fbsd_types[] = {
    {"ext2", "ext2fs"}, {"ext3", "ext2fs"}, {"ext4", "ext2fs"}, {"vfat", "msdosfs"},
    {"iso9660", "cd9660"}, {"ufs1", "ufs"}, {"ufs2", "ufs"},
};

static const char *
kernel_type(const char *name)
{
  size_t i;

  for (i = 0; i < LEN(fbsd_types); i++)
    if (strcmp(name, fbsd_types[i].name) == 0)
      return fbsd_types[i].kernel;
  return name;
}

/* data is the filesystem's options as name or name=value, comma separated.
 * a bind is a nullfs mount, and a remount is an update of the mount */
int
blockdev_mount(const char *dev, const char *dir, const char *fstype, int flags, const char *data)
{
  struct iovec      *iov;
  char              *opts, *tok, *eq;
  size_t             n = 0, nopts = 1, i;
  unsigned long long cur = 0;
  int                rc, e, mflags = 0;

  if (flags & BLOCKDEV_BIND)
    fstype = "nullfs";
  if (!fstype || (flags & ~FBSD_MOUNT_FLAGS)) {
    errno = EINVAL;
    return -1;
  }
  if ((flags & BLOCKDEV_REMOUNT) && mountedflags(dir, &cur) < 0)
    return -1;
  if (data)
    for (const char *c = data; *c; c++)
      if (*c == ',')
        nopts++;
  iov  = ecalloc(2 * (nopts + FBSD_FIXED_PAIRS), sizeof(*iov));
  opts = estrdup(data ? data : "");

  iov_pair(iov, &n, "fstype", kernel_type(fstype));
  iov_pair(iov, &n, "fspath", dir);
  iov_pair(iov, &n, "from", dev);
  if (flags & BLOCKDEV_REMOUNT) {
    iov_pair(iov, &n, "update", NULL);
    mflags |= MNT_UPDATE;
  }
  /* an update changes only the options it names, so the switches it clears are named by their negatives */
  for (i = 0; i < sizeof(fbsd_switch) / sizeof(fbsd_switch[0]); i++) {
    if (flags & fbsd_switch[i].bit)
      iov_pair(iov, &n, fbsd_switch[i].on, NULL);
    else if ((flags & BLOCKDEV_REMOUNT) && (cur & fbsd_switch[i].mnt))
      iov_pair(iov, &n, fbsd_switch[i].off, NULL);
  }
  for (char *p = opts; (tok = strsep(&p, ",")) != NULL;) {
    if (!*tok)
      continue;
    if ((eq = strchr(tok, '=')) != NULL) {
      *eq = '\0';
      iov_pair(iov, &n, tok, eq + 1);
    } else {
      iov_pair(iov, &n, tok, NULL);
    }
  }
  rc = nmount(iov, (unsigned int)n, mflags);
  e  = errno;
  free(opts);
  free(iov);
  errno = e;
  return rc;
}

int
blockdev_unmount(const char *dir, int flags)
{
  if (flags & ~BLOCKDEV_FORCE) {
    errno = EINVAL;
    return -1;
  }
  return unmount(dir, flags & BLOCKDEV_FORCE ? MNT_FORCE : 0);
}
