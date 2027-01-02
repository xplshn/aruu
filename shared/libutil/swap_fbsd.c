/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../swap.h"

#include <sys/syscall.h>

#include <errno.h>
#include <unistd.h>

/* the calls of the kernel itself: it takes no flags to start paging, and the flags of a stop are
 * for forcing it, which nothing asks for. its pager keeps off the first blocks of a device, so a
 * header written there stays */
int
swap_on(const char *path, int flags)
{
  if (flags) {
    errno = EINVAL;
    return -1;
  }
  return syscall(SYS_swapon, path) < 0 ? -1 : 0;
}

int
swap_off(const char *path)
{
  return syscall(SYS_swapoff, path, 0) < 0 ? -1 : 0;
}
