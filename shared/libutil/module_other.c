/* see LICENSE file for copyright and license details */
#include "../module.h"

#include <errno.h>

int
module_load(const char *file, const char *params)
{
  (void)file;
  (void)params;
  errno = ENOTSUP;
  return -1;
}

int
module_unload(const char *name, int flags)
{
  (void)name;
  (void)flags;
  errno = ENOTSUP;
  return -1;
}

int
module_each(void (*fn)(const struct Module *, void *), void *arg)
{
  (void)fn;
  (void)arg;
  errno = ENOTSUP;
  return -1;
}
