/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

#include "../source.h"
#include "../swap.h"

#include <sys/swap.h>

int
swap_on(const char *path, int flags)
{
  int f = 0;

  if (flags & SWAP_DISCARD)
    f |= SWAP_FLAG_DISCARD;
  if (flags & SWAP_PREFER)
    f |= SWAP_FLAG_PREFER;
  return swapon(path, f);
}

int
swap_off(const char *path)
{
  return swapoff(path);
}
