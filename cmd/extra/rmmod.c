/* see LICENSE file for copyright and license details */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "module.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-fw] module...\n", argv0);
}

// ?man rmmod: remove a module from the kernel
// ?man arguments: module...
// ?man Rmmod removes a kernel module from the running kernel.
// ?man -f: Force removal of a module even if it is busy or in use.
// ?man -w: Wait for the module to become unused before removing, where the kernel can.
int
main(int argc, char *argv[])
{
  char *p;
  int   i;
  int   flags = 0;

  ARGBEGIN
  {
    case 'f':
      flags |= MODULE_FORCE;
      break;
    case 'w':
      flags |= MODULE_WAIT;
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc < 1)
    usage();

  for (i = 0; i < argc; i++) {
    p = strrchr(argv[i], '.');
    if (p && !strcmp(p, ".ko"))
      *p = '\0';
    if (module_unload(argv[i], flags) < 0)
      eprintf("removing %s:", argv[i]);
  }

  return 0;
}
