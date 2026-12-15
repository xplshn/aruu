/* see LICENSE file for copyright and license details */
/* the table of mounts is the kernel's own: it names the kind, where Linux has a number */
#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <sys/mount.h>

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
