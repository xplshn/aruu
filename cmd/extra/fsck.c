/* see LICENSE file for copyright and license details */
#include "diskutil.h"
#include "fstab.h"
#include "util.h"
#include "wexec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aruu_paths.h"

#define FSTAB     ARUU_PATH_FSTAB
#define MAXPASSES 8
/* the bits of the status of fsck(8) */
#define CORRECTED 1  /* the checker repaired something */
#define FAILED    8  /* the check could not be made */
#define USAGE     16 /* the command line is wrong */
#define SIGNALLED 32 /* the checker was ended by a signal */

static void
usage(void)
{
  weprintf("usage: %s [-npy] [-R] -A | [-t type] source ...\n", argv0);
  exit(USAGE);
}

/* the checker of a type is fsck.TYPE, but for the ones that one program checks, or that it names its own way */
static const struct {
  const char *type, *helper;
} helpers[] = {
    {"ext2", "fsck.ext4"},
    {"ext3", "fsck.ext4"},
    {"vfat", "fsck.fat"},
    {"ufs", "fsck_ffs"},
    {"msdosfs", "fsck_msdosfs"},
};

/* one file system: its source resolved as mount does, its type from the fstab or from what is on the device, and the checker
 * of that type run on it. a type with no checker fails: a check was asked for, and a file system left unchecked would
 * look checked. the passes of -A never reach one with passno 0 */
static int
check(const char *source, const char *type, const char *mode)
{
  char        devbuf[4096], typebuf[64], helper[80];
  const char *dev, *found;
  char       *args[4];
  size_t      i;
  int         n = 0, r;

  if (!(dev = blockdev_resolve_source(source, devbuf, sizeof devbuf))) {
    weprintf("%s: no such device\n", source);
    return FAILED;
  }
  if (!type || !*type || !strcmp(type, "auto")) {
    if (!(found = blockdev_fs_type(dev, typebuf, sizeof typebuf))) {
      weprintf("%s: the type of the file system is not known\n", dev);
      return FAILED;
    }
    type = found;
  }
  snprintf(helper, sizeof helper, "fsck.%s", type);
  for (i = 0; i < sizeof helpers / sizeof *helpers; i++)
    if (!strcmp(type, helpers[i].type))
      snprintf(helper, sizeof helper, "%s", helpers[i].helper);
  if (!wwhich(helper)) {
    weprintf("%s: no checker %s for type %s\n", dev, helper, type);
    return FAILED;
  }
  args[n++] = helper;
  if (mode)
    args[n++] = (char *)mode;
  args[n++] = (char *)dev;
  args[n]   = NULL;
  r = wexecvp(helper, args);
  /* what a checker says is its own status; a failure to run it or its end by a signal is not one */
  if (r < 0 || r == 126 || r == 127)
    return FAILED;
  return r > 128 ? SIGNALLED : r;
}

// ?man fsck: check file systems
// ?man arguments: [source ...]
// ?man fsck runs the checker of the type of each file system on it: fsck.TYPE, or fsck.ext4 for ext2 and
// ?man ext3 and fsck.fat for vfat. the type is the one the fstab gives, or what is on the device. a type with no
// ?man checker is a failure, said once. with -A it checks every file system of the fstab that has a pass number,
// ?man pass by pass, and a failure of one marked nofail is not counted. the exit status is what the checkers said,
// ?man or them all: 1 when one repaired something, 4 when one left a fault, 8 for any other failure of one
int
main(int argc, char *argv[])
{
  const char *mode = NULL, *type = NULL;
  int         all = 0, noroot = 0, pass, rc = 0, r;
  FILE       *fp;
  struct FsTabEntry me;

  ARGBEGIN
  {
    // ?man -A:check every file system of /etc/fstab that has a pass number, in the order of the numbers
    case 'A':
      all = 1;
      break;
    // ?man -R:with -A, leave out the root, which a boot checks on its own before it makes it writable
    case 'R':
      noroot = 1;
      break;
    // ?man -n:only look: change nothing
    case 'n':
      mode = "-n";
      break;
    // ?man -p:repair what is safe to, say what is not
    case 'p':
      mode = "-p";
      break;
    // ?man -y:repair all it can
    case 'y':
      mode = "-y";
      break;
    // ?man -t:the type of the file system, when the device does not say
    case 't':
      type = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND
  if (all == (argc > 0) || (noroot && !all))
    usage();

  if (!all) {
    for (; *argv; argv++)
      rc |= check(*argv, type, mode);
    return rc;
  }
  /* the numbers are passes: all of the 1s, then the 2s, and so on, and a 0 is not checked */
  for (pass = 1; pass <= MAXPASSES; pass++) {
    if (!(fp = fopen(FSTAB, "r"))) {
      weprintf("open %s:", FSTAB);
      return rc | FAILED;
    }
    memset(&me, 0, sizeof(me));
    while ((r = fstab_next(fp, &me)) == 1) {
      if (me.passno != pass || fstab_has(me.opts, FSTAB_OPT_NOAUTO) || (noroot && !strcmp(me.dir, "/"))) {
        fstab_free(&me);
        continue;
      }
      r = check(me.fsname, me.type, mode);
      if ((r & ~CORRECTED) && fstab_has(me.opts, FSTAB_OPT_NOFAIL))
        r &= CORRECTED;
      rc |= r;
      fstab_free(&me);
    }
    if (r < 0) {
      weprintf("%s:", FSTAB);
      rc |= FAILED;
    }
    fclose(fp);
  }
  return rc;
}
