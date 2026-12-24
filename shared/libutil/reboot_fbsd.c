/* see LICENSE file for copyright and license details */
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
