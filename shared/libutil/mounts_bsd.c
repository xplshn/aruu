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
      {MNT_NOEXEC, "noexec"},
      {MNT_NOSUID, "nosuid"},
      {MNT_NOATIME, "noatime"},
/* openbsd has no such flag */
#ifdef MNT_NOSYMFOLLOW
      {MNT_NOSYMFOLLOW, "nosymfollow"},
#endif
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

/* in a chroot the table still names every mount from the root of the kernel. the one of path under
 * root (n bytes of it), or NULL for one that cannot be reached, which linux leaves out of its table
 * as well */
static const char *
within(const char *path, const char *root, size_t n)
{
  if (n == 1)
    return path;
  if (strncmp(path, root, n))
    return NULL;
  if (!path[n])
    return "/";
  return path[n] == '/' ? path + n : NULL;
}

int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  struct statfs          *tab, root;
  struct FilesystemMount *list;
  const char             *path;
  size_t                  rootlen, k = 0;
  int                     n, i;

  *mounts = NULL;
  *count  = 0;
  if (statfs("/", &root) < 0)
    return -1;
  rootlen = strlen(root.f_mntonname);
  n       = getmntinfo(&tab, MNT_NOWAIT);
  if (n <= 0) {
    errno = n < 0 ? errno : ENOENT;
    return -1;
  }
  list = emalloc(n * sizeof(*list));
  for (i = 0; i < n; i++) {
    if (!(path = within(tab[i].f_mntonname, root.f_mntonname, rootlen)))
      continue;
    list[k].source = estrdup(tab[i].f_mntfromname);
    list[k].type   = estrdup(tab[i].f_fstypename);
    list[k].path   = estrdup(path);
    list[k].opts   = opts_of(tab[i].f_flags);
    k++;
  }
  *mounts = list;
  *count  = k;
  return 0;
}
