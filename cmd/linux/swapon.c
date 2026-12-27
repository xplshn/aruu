/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn, another libc ignores this */
#define _PMUSL_NO_WARN

#include <sys/swap.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fstab.h"
#include "util.h"
#include "aruu_paths.h"

static void
usage(void)
{
  eprintf("usage: %s [-dp] -a | device\n", argv0);
}

// ?man swapon: enable swap devices
// ?man arguments: -a | device
// ?man enable paging and swapping on specified devices
int
main(int argc, char *argv[])
{
  int           i;
  int           ret   = 0;
  int           flags = 0;
  int           all   = 0;
  struct FsTabEntry me;
  FILE         *fp;
  int           r;

  ARGBEGIN
  {
    // ?man -a: print or show all entries
    case 'a':
      all = 1;
      break;
    // ?man -d: specify directory
    case 'd':
      flags |= SWAP_FLAG_DISCARD;
      break;
    // ?man -p: preserve file attributes
    case 'p':
      flags |= SWAP_FLAG_PREFER;
      break;
    default:
      usage();
  }
  ARGEND;

  if ((!all && argc < 1) || (all && argc > 0))
    usage();

  if (all) {
    fp = fopen(ARUU_PATH_FSTAB, "r");
    if (!fp)
      eprintf("open %s:", ARUU_PATH_FSTAB);
    memset(&me, 0, sizeof(me));
    while ((r = fstab_next(fp, &me)) == 1) {
      if (strcmp(me.type, FSTAB_TYPE_SWAP) == 0 && !fstab_has(me.opts, FSTAB_OPT_NOAUTO)) {
        if (swapon(me.fsname, flags) < 0) {
          weprintf("swapon %s:", me.fsname);
          ret = 1;
        }
      }
      fstab_free(&me);
    }
    if (r < 0) {
      weprintf("%s:", ARUU_PATH_FSTAB);
      ret = 1;
    }
    fclose(fp);
  } else {
    for (i = 0; i < argc; i++) {
      if (swapon(argv[i], flags) < 0) {
        weprintf("swapon %s:", argv[i]);
        ret = 1;
      }
    }
  }
  return ret;
}
