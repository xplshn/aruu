/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../reboot.h"

#include <sys/types.h>
#include <sys/reboot.h>

#include <unistd.h>

int
machine_reboot(int how)
{
  int flags;

  switch (how) {
    case REBOOT_POWEROFF:
      flags = RB_HALT | RB_POWEROFF;
      break;
    case REBOOT_RESTART:
      flags = RB_AUTOBOOT;
      break;
    default:
      flags = RB_HALT;
      break;
  }
  return reboot(flags);
}
