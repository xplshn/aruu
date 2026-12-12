#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <errno.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/types.h>

int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  *mounts = NULL;
  *count  = 0;
  errno   = ENOTSUP;
  return -1;
}

/* statvfs is what posix has: no number for the kind of filesystem */
int
fs_get_info(const char *path, int fd, struct FilesystemInfo *info)
{
  struct statvfs st;

  if ((path ? statvfs(path, &st) : fstatvfs(fd, &st)) < 0)
    return -1;
  info->id      = st.f_fsid;
  info->namelen = st.f_namemax;
  info->type    = 0;
  strlcpy(info->type_name, "unknown", sizeof(info->type_name));
  info->bsize   = st.f_bsize;
  info->frsize  = st.f_frsize;
  info->blocks  = st.f_blocks;
  info->bfree   = st.f_bfree;
  info->bavail  = st.f_bavail;
  info->files   = st.f_files;
  info->ffree   = st.f_ffree;
  return 0;
}
