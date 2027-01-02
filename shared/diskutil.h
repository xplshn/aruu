/* see LICENSE file for copyright and license details */
#ifndef ARUU_DISKUTIL_H
#define ARUU_DISKUTIL_H

#include "aruu_paths.h"

#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

/* The formatter uses 4 KiB blocks and 32-bit on-disk block counts. */
#define MKFS_EXT4_BLOCK_SIZE 4096
static inline int
mkfs_ext4_size_ok(uint64_t bytes)
{
  return bytes >= (8U << 20) && bytes / MKFS_EXT4_BLOCK_SIZE <= UINT32_MAX;
}

struct BlockDev {
  int      fd;
  uint64_t size;
  size_t   sec_size;
  int      dirty; // written to: the kernel's view of the table is stale
};

struct BlockDevInfo {
  char     name[32];
  char     path[128];
  char     type[16];
  uint64_t size;
  int      major;
  int      minor;
  char     mountpoint[256];
  char     fstype[32];
  char     model[64]; // what the disk calls itself, "" when it does not say
  int      removable; // made to be pulled out: a USB stick, a card. a partition takes its disk's
  struct BlockDevInfo *parts;
  struct BlockDevInfo *next;
};

int blockdev_open(struct BlockDev *dev, const char *path, int writable);
int blockdev_read(struct BlockDev *dev, uint64_t sector, void *buf, size_t sector_count);
int blockdev_write(struct BlockDev *dev, uint64_t sector, const void *buf, size_t sector_count);
/* len bytes from the start of sector, whatever the size of one. a table is 512 bytes and a sector
 * may be 4096, so one sector read into what holds the table would write past it. the rest of the
 * last sector is written as zeros */
int  blockdev_read_bytes(struct BlockDev *dev, uint64_t sector, void *buf, size_t len);
int  blockdev_write_bytes(struct BlockDev *dev, uint64_t sector, const void *buf, size_t len);
void blockdev_close(struct BlockDev *dev);

int blockdev_detect_fs(
    struct BlockDev *dev,
    char            *type,
    size_t           type_sz,
    char            *label,
    size_t           label_sz,
    char            *uuid,
    size_t           uuid_sz
);

struct BlockDevInfo *blockdev_get_list(void);
/* a source of the fstab as a path (LABEL= and UUID= looked for on the disks, anything else as it
 * is; null when none has it), and the type of the filesystem on a device as its name, in buf (null
 * when it has none the probe knows) */
const char *blockdev_resolve_source(const char *src, char *buf, size_t bufsz);
const char *blockdev_fs_type(const char *devpath, char *buf, size_t bufsz);
void        blockdev_free_list(struct BlockDevInfo *list);

/* a backend per kernel: the size of a device, rereading a table written
 * to it, and the list of disks. blockdev_probe_list opens the names most
 * systems give disks, for a kernel that has no way to list them */
void                 blockdev_check_loop(const struct stat *, const char *);
void                 blockdev_sys_size(struct BlockDev *dev);
void                 blockdev_sys_reread(struct BlockDev *dev);
struct BlockDevInfo *blockdev_probe_list(void);

/* what a tool that writes a disk asks of its system, a file each (blockclaim, blockconfine,
 * blockgeom), the answer of a system with none being no flag, no confinement, no device.
 * claim_flags: what open(2) takes to claim a device the kernel may hold mounted, OR-ed in.
 * check_flags: the same for the checker of dev, which takes no claim on one that is only mounted
 * read-only. confine: the tool limited to what a disk tool needs, where the system can. geometry:
 * st, a device of this system, sized into dev, with where it starts and the geometry it says; 0
 * when st is no device here. dry says nothing is written, so a mounted one stays allowed */
struct BlockGeom {
  uint64_t start;    /* bytes from the start of the disk */
  unsigned spt, hds; /* sectors per track and heads, 0 when unknown */
};
int  blockdev_claim_flags(void);
int  blockdev_check_flags(const char *dev);
void blockdev_confine(void);
int  blockdev_geometry(
     const struct stat *st, const char *path, int dry, struct BlockDev *dev, struct BlockGeom *geom
 );

/* mounting, by backend too. the flags are these whatever a kernel calls
 * them, and data is the filesystem's own options, NULL for none. a flag the
 * system has no way to give is EINVAL, and nothing is done. each is -1 with
 * errno set where it fails, ENOSYS where the kernel has no backend */
#define BLOCKDEV_RDONLY     0x0001
#define BLOCKDEV_NOSUID     0x0002
#define BLOCKDEV_NODEV      0x0004
#define BLOCKDEV_NOEXEC     0x0008
#define BLOCKDEV_NOATIME    0x0010
#define BLOCKDEV_SYNC       0x0020
#define BLOCKDEV_DIRSYNC    0x0040
#define BLOCKDEV_NODIRATIME 0x0080
#define BLOCKDEV_MANDLOCK   0x0100
#define BLOCKDEV_RELATIME   0x0200
#define BLOCKDEV_REMOUNT    0x0400
#define BLOCKDEV_BIND       0x0800
#define BLOCKDEV_MOVE       0x1000
#define BLOCKDEV_REC        0x2000
/* what unmount takes, in the same bits: force the unmount, or detach it so
 * it happens when the filesystem is no longer busy */
#define BLOCKDEV_FORCE  0x4000
#define BLOCKDEV_DETACH 0x8000
int
blockdev_mount(const char *dev, const char *dir, const char *fstype, int flags, const char *data);
int blockdev_unmount(const char *dir, int flags);
/* the kernel made to see a filesystem it has mounted read-only as a check left
 * it: 0 when it does, 1 when only a reboot shows it a repair, -1 with errno set
 * where asking failed */
struct FilesystemMount;
int blockdev_reload(const struct FilesystemMount *mount);
/* the unit holding disk, a name as blockdev_get_list gives it, let go and
 * powered off so it can be pulled. its filesystems must be unmounted first */
int blockdev_poweroff(const char *disk);

#endif
