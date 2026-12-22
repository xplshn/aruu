#include "../source.h"
#include "../filesystem.h"
#include "../aruu_paths.h"
#include "../util.h"

#include <mntent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  struct FilesystemMount *list = NULL;
  struct mntent          *me;
  FILE                   *fp;
  size_t                  n = 0;

  *mounts = NULL;
  *count  = 0;
  fp      = setmntent(ARUU_LINUX_PATH_PROC_MOUNTS, "r");
  if (!fp)
    return -1;

  while ((me = getmntent(fp)) != NULL) {
    list           = erealloc(list, (n + 1) * sizeof(*list));
    list[n].source = estrdup(me->mnt_fsname);
    list[n].type   = estrdup(me->mnt_type);
    list[n].path   = estrdup(me->mnt_dir);
    list[n].opts   = estrdup(me->mnt_opts);
    n++;
  }
  endmntent(fp);

  *mounts = list;
  *count  = n;
  return 0;
}
