#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <stddef.h>
#include <sys/types.h>

struct FilesystemStatus {
  unsigned long long block_size;
  unsigned long long total_blocks;
  unsigned long long free_blocks;
};

struct FilesystemMount {
  char *source;
  char *type;
  char *path;
  char *opts; /* the options it is mounted with, as the fstab says them: ro,nosuid */
};

/* a filesystem as stat -f shows it. type is the kernel's number for the
 * kind of filesystem, 0 where it has none, and type_name says what kind it is,
 * as the kernel names it or as the number is known */
struct FilesystemInfo {
  unsigned long long id;
  long               namelen;
  long               type;
  char               type_name[16];
  long               bsize;
  long               frsize;
  unsigned long long blocks;
  unsigned long long bfree;
  unsigned long long bavail;
  unsigned long long files;
  unsigned long long ffree;
};

int  fs_get_status(const char *, struct FilesystemStatus *);
int  fs_get_mounts(struct FilesystemMount **, size_t *);
void fs_free_mounts(struct FilesystemMount *, size_t);
/* the filesystem path is on, or fd's when path is null */
int fs_get_info(const char *, int, struct FilesystemInfo *);

/* each kernel packs the two numbers of a device its own way */
unsigned int fs_devmajor(dev_t);
unsigned int fs_devminor(dev_t);
dev_t        fs_makedev(unsigned int, unsigned int);

/* space for len bytes at off of fd, the file's contents kept. 0, or an error number (as posix_fallocate), so that a
 * system without it has the same call */
int prealloc(int fd, off_t off, off_t len);

#endif
