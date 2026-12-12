/* see LICENSE file for copyright and license details */
/* the table of mounts and the kind of a filesystem are the kernel's own: it names the kind, where Linux has a number */
#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <sys/mount.h>
#include <sys/statvfs.h>

#include <errno.h>
#include <string.h>

/* the flags of a mount as the words of the fstab, in the order mount prints them */
static char *
opts_of(unsigned long flags)
{
  static const struct {
    unsigned long long flag;
    const char        *word;
  } words[] = {
      {MNT_SYNCHRONOUS, "sync"},
      {MNT_NOEXEC,      "noexec"},
      {MNT_NOSUID,      "nosuid"},
      {MNT_NOATIME,     "noatime"},
      {MNT_NOSYMFOLLOW, "nosymfollow"},
  };
  char   buf[128];
  size_t i;

  strlcpy(buf, flags & MNT_RDONLY ? "ro" : "rw", sizeof(buf));
  for (i = 0; i < sizeof(words) / sizeof(*words); i++) {
    if (flags & words[i].flag) {
      strlcat(buf, ",", sizeof(buf));
      strlcat(buf, words[i].word, sizeof(buf));
    }
  }
  return estrdup(buf);
}

int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  struct statfs          *tab;
  struct FilesystemMount *list;
  int                     n, i;

  *mounts = NULL;
  *count  = 0;
  n       = getmntinfo(&tab, MNT_NOWAIT);
  if (n <= 0) {
    errno = n < 0 ? errno : ENOENT;
    return -1;
  }
  list = emalloc(n * sizeof(*list));
  for (i = 0; i < n; i++) {
    list[i].source = estrdup(tab[i].f_mntfromname);
    list[i].type   = estrdup(tab[i].f_fstypename);
    list[i].path   = estrdup(tab[i].f_mntonname);
    list[i].opts   = opts_of(tab[i].f_flags);
  }
  *mounts = list;
  *count  = n;
  return 0;
}

int
fs_get_info(const char *path, int fd, struct FilesystemInfo *info)
{
  struct statfs st;

  if ((path ? statfs(path, &st) : fstatfs(fd, &st)) < 0)
    return -1;
  info->id      = (unsigned long long)st.f_fsid.__val[0] | ((unsigned long long)st.f_fsid.__val[1] << 32);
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
