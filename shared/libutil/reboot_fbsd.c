/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn, another libc ignores this */
#define _PMUSL_NO_WARN

#include "../source.h"
#include "../reboot.h"

#include <sys/reboot.h>
#include <unistd.h>

int
machine_reboot(int how)
{
  int cmd;

  switch (how) {
    case REBOOT_POWEROFF:
      cmd = RB_POWEROFF;
      break;
    case REBOOT_RESTART:
      cmd = RB_AUTOBOOT;
      break;
    default:
      cmd = RB_HALT;
      break;
  }
  return reboot(cmd);
}
