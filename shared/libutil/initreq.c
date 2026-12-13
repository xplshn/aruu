/* see LICENSE file for copyright and license details */
#include "../reboot.h"

#include <signal.h>

int
init_request(int how)
{
  static const int sig[] = {
      [REBOOT_HALT]     = ARUU_INIT_HALT,
      [REBOOT_POWEROFF] = ARUU_INIT_POWEROFF,
      [REBOOT_RESTART]  = ARUU_INIT_RESTART,
  };

  return kill(1, sig[how]);
}
