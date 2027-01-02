/* see LICENSE file for copyright and license details */

#include "source.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "reboot.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-f] [-p | -r]\n", argv0);
}

// ?man halt: halt or reboot
// ?man Halt, poweroff, or reboot the machine: init stops the services, ends every process and makes the root read-only
// ?man first, unless -f asks the kernel at once.
int
main(int argc, char *argv[])
{
  int fflag = 0, pflag = 0, rflag = 0;
  int how = REBOOT_HALT;

  ARGBEGIN
  {
    // ?man -f: Ask the kernel at once, without init: what still runs is not stopped.
    case 'f':
      fflag = 1;
      break;
    // ?man -p: Power off.
    case 'p':
      pflag = 1;
      break;
    // ?man -r: Restart.
    case 'r':
      rflag = 1;
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc > 0)
    usage();

  if (pflag && rflag)
    usage();

  if (pflag)
    how = REBOOT_POWEROFF;
  if (rflag)
    how = REBOOT_RESTART;

  if (!fflag) {
    if (init_request(how) < 0)
      eprintf("telling init:");
    return 0;
  }
  sync();
  if (machine_reboot(how) < 0)
    eprintf("reboot:");
  return 0;
}
