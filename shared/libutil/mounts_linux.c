#include "../source.h"
#include "../fstab.h"
#include "../filesystem.h"
#include "../aruu_paths.h"
#include "../util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  struct FilesystemMount *list = NULL;
  struct FsTabEntry       e;
  FILE                   *fp;
  size_t                  n = 0;
  int                     r;

  *mounts = NULL;
  *count  = 0;
  fp      = fopen(ARUU_LINUX_PATH_PROC_MOUNTS, "r");
  if (!fp)
    return -1;

  memset(&e, 0, sizeof(e));
  while ((r = fstab_next(fp, &e)) == 1) {
    list           = erealloc(list, (n + 1) * sizeof(*list));
    list[n].source = e.fsname;
    list[n].type   = e.type;
    list[n].path   = e.dir;
    list[n].opts   = e.opts;
    n++;
    e.fsname = e.dir = e.type = e.opts = NULL;
  }
  fclose(fp);
  if (r < 0) {
    fs_free_mounts(list, n);
    return -1;
  }

  *mounts = list;
  *count  = n;
  return 0;
}
