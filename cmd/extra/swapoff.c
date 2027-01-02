/* see LICENSE file for copyright and license details */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aruu_paths.h"
#include "diskutil.h"
#include "fstab.h"
#include "swap.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s -a | device\n", argv0);
}

static int
off(const char *source)
{
  char        buf[PATH_MAX];
  const char *dev = blockdev_resolve_source(source, buf, sizeof(buf));

  if (!dev) {
    weprintf("swapoff %s: no device has it\n", source);
    return 1;
  }
  if (swap_off(dev) < 0) {
    weprintf("swapoff %s:", dev);
    return 1;
  }
  return 0;
}

// ?man swapoff: disable swap devices
// ?man synopsis: -a
// ?man synopsis: device
// ?man Disable paging and swapping on specified devices.
int
main(int argc, char *argv[])
{
  int               i;
  int               ret = 0;
  int               all = 0;
  struct FsTabEntry me;
  FILE             *fp;
  int               r;

  ARGBEGIN
  {
    // ?man -a: Every swap line of the fstab.
    case 'a':
      all = 1;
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
      if (strcmp(me.type, FSTAB_TYPE_SWAP) == 0)
        ret |= off(me.fsname);
      fstab_free(&me);
    }
    if (r < 0) {
      weprintf("%s:", ARUU_PATH_FSTAB);
      ret = 1;
    }
    fclose(fp);
  } else {
    for (i = 0; i < argc; i++)
      ret |= off(argv[i]);
  }
  return ret;
}
