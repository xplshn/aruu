/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

#include "../source.h"
#include "../reboot.h"

#include <sys/syscall.h>

#include <unistd.h>

/* the flags of the kernel itself, given to its own call: the reboot of a libc may take the numbers
 * of another kernel */
#define FBSD_RB_AUTOBOOT 0x0
#define FBSD_RB_HALT     0x8
#define FBSD_RB_POWEROFF 0x4000

int
machine_reboot(int how)
{
  int cmd;

  switch (how) {
    case REBOOT_POWEROFF:
      cmd = FBSD_RB_POWEROFF;
      break;
    case REBOOT_RESTART:
      cmd = FBSD_RB_AUTOBOOT;
      break;
    default:
      cmd = FBSD_RB_HALT;
      break;
  }
  return syscall(SYS_reboot, cmd);
}
