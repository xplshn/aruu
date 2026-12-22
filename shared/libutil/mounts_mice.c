/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../filesystem.h"
#include "../util.h"

#include <sys/mount.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct list {
  struct FilesystemMount *mounts;
  size_t                  count;
};

/* the flags of a mount as the words of the fstab, in the order mount prints them */
static char *
opts_of(unsigned long flags)
{
  static const struct {
    unsigned long flag;
    const char   *word;
  } words[] = {
      {MS_SYNCHRONOUS, "sync"},
      {MS_NOEXEC,      "noexec"},
      {MS_NOSUID,      "nosuid"},
      {MS_NOATIME,     "noatime"},
      {MS_NOSYMFOLLOW, "nosymfollow"},
  };
  char   buf[128];
  size_t i;

  strlcpy(buf, flags & MS_RDONLY ? "ro" : "rw", sizeof(buf));
  for (i = 0; i < sizeof(words) / sizeof(*words); i++) {
    if (flags & words[i].flag) {
      strlcat(buf, ",", sizeof(buf));
      strlcat(buf, words[i].word, sizeof(buf));
    }
  }
  return estrdup(buf);
}

static int
add(void *arg, const char *source, const char *dir, const char *type, unsigned long flags)
{
  struct list *l = arg;

  l->mounts                     = erealloc(l->mounts, (l->count + 1) * sizeof(*l->mounts));
  l->mounts[l->count].source    = estrdup(source);
  l->mounts[l->count].type      = estrdup(type);
  l->mounts[l->count].path      = estrdup(dir);
  l->mounts[l->count++].opts    = opts_of(flags);
  return 0;
}

int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  struct list l = {NULL, 0};

  *mounts = NULL;
  *count  = 0;
  if (getmounts(add, &l) < 0) {
    fs_free_mounts(l.mounts, l.count);
    return -1;
  }
  *mounts = l.mounts;
  *count  = l.count;
  return 0;
}
