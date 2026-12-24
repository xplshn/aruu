/* see LICENSE file for copyright and license details */
/* the table of mounts and the kind of a filesystem are the kernel's own: it names the kind, where Linux has a number */
#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <sys/mount.h>
#include <sys/statvfs.h>

#include <errno.h>
#include <string.h>

int
fs_get_info(const char *path, int fd, struct FilesystemInfo *info)
{
  struct statfs st;

  if ((path ? statfs(path, &st) : fstatfs(fd, &st)) < 0)
    return -1;
  /* the two words are signed in fsid_t: cast each to unsigned so a negative one does not fill the high bits */
  info->id      = (unsigned long long)(unsigned)st.f_fsid.val[0] | ((unsigned long long)(unsigned)st.f_fsid.val[1] << 32);
  info->namelen = st.f_namemax;
  info->type    = st.f_type;
  strlcpy(info->type_name, st.f_fstypename, sizeof(info->type_name));
  info->bsize  = st.f_bsize;
  info->frsize = st.f_bsize;
  info->blocks = st.f_blocks;
  info->bfree  = st.f_bfree;
  info->bavail = st.f_bavail;
  info->files  = st.f_files;
  info->ffree  = st.f_ffree;
  return 0;
}
