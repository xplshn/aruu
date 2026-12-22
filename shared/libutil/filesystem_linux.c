#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <stdlib.h>
#include <string.h>
#include <sys/statfs.h>

static const char *
type_name(long type)
{
  switch (type) {
    case 0x9fa0:
      return "proc";
    case 0x62656567:
      return "beegfs";
    case 0xef53:
      return "ext2/ext3";
    case 0x1cd1:
      return "devpctld";
    case 0xf15f:
      return "ecryptfs";
    case 0x65737566:
      return "fuse";
    case 0x4d44:
      return "msdos";
    case 0x564c:
      return "novell";
    case 0x6969:
      return "nfs";
    case 0x534f4654:
      return "overlay";
    case 0x73717368:
      return "squashfs";
    case 0x01021994:
      return "tmpfs";
    case 0x858458f6:
      return "ramfs";
    default:
      return "unknown";
  }
}

int
fs_get_info(const char *path, int fd, struct FilesystemInfo *info)
{
  struct statfs st;

  if ((path ? statfs(path, &st) : fstatfs(fd, &st)) < 0)
    return -1;
  info->id =
      (unsigned long long)st.f_fsid.__val[0] | ((unsigned long long)st.f_fsid.__val[1] << 32);
  info->namelen = st.f_namelen;
  info->type    = st.f_type;
  strlcpy(info->type_name, type_name(st.f_type), sizeof(info->type_name));
  info->bsize   = st.f_bsize;
  info->frsize  = st.f_frsize;
  info->blocks  = st.f_blocks;
  info->bfree   = st.f_bfree;
  info->bavail  = st.f_bavail;
  info->files   = st.f_files;
  info->ffree   = st.f_ffree;
  return 0;
}
