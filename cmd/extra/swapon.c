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
  eprintf("usage: %s [-dp] -a | device\n", argv0);
}

/* the source of a line, a path or LABEL= or UUID=, and paging started on it. 0, or 1 with what
 * failed said */
static int
on(const char *source, int flags)
{
  char        buf[PATH_MAX];
  const char *dev = blockdev_resolve_source(source, buf, sizeof(buf));

  if (!dev) {
    weprintf("swapon %s: no device has it\n", source);
    return 1;
  }
  if (swap_on(dev, flags) < 0) {
    weprintf("swapon %s:", dev);
    return 1;
  }
  return 0;
}

// ?man swapon: enable swap devices
// ?man synopsis: [-dp] -a
// ?man synopsis: [-dp] device
// ?man Enable paging and swapping on specified devices
// ?man A device may be given as LABEL= or UUID=. A flag the kernel has no way to honour fails the call.
int
main(int argc, char *argv[])
{
  int               i;
  int               ret   = 0;
  int               flags = 0;
  int               all   = 0;
  struct FsTabEntry me;
  FILE             *fp;
  int               r;

  ARGBEGIN
  {
    // ?man -a: Every swap line of the fstab.
    case 'a':
      all = 1;
      break;
    // ?man -d: Discard the blocks of the area that paging has freed.
    case 'd':
      flags |= SWAP_DISCARD;
      break;
    // ?man -p: Give the area a priority over the others.
    case 'p':
      flags |= SWAP_PREFER;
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
        ret |= on(me.fsname, flags);
      }
      fstab_free(&me);
    }
    if (r < 0) {
      weprintf("%s:", ARUU_PATH_FSTAB);
      ret = 1;
    }
    fclose(fp);
  } else {
    for (i = 0; i < argc; i++)
      ret |= on(argv[i], flags);
  }
  return ret;
}
