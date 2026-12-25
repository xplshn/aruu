/* see LICENSE file for copyright and license details */
#include "../swap.h"

#include <errno.h>

int
swap_on(const char *path, int flags)
{
  (void)path;
  (void)flags;
  errno = ENOTSUP;
  return -1;
}

int
swap_off(const char *path)
{
  (void)path;
  errno = ENOTSUP;
  return -1;
}
