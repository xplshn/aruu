#include "../source.h"
#include "../filesystem.h"

#include <errno.h>

/* a system that has no way to say what is mounted */
int
fs_get_mounts(struct FilesystemMount **mounts, size_t *count)
{
  *mounts = NULL;
  *count  = 0;
  errno   = ENOTSUP;
  return -1;
}
