/* see LICENSE file for copyright and license details */
#include "diskutil.h"
#include "filesystem.h"
#include "fstab.h"
#include "util.h"
#include "wexec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "aruu_paths.h"

#define FSTAB     ARUU_PATH_FSTAB
#define MAXPASSES 8
/* the bits of the status of fsck(8) */
#define CORRECTED 1  /* the checker repaired something */
#define REBOOT    2  /* and the kernel sees it only after a reboot */
#define FAILED    8  /* the check could not be made */
#define USAGE     16 /* the command line is wrong */
#define SIGNALLED 32 /* the checker was ended by a signal */

static void
usage(void)
{
  weprintf("usage: %s [-npy] [-R] -A | [-t type] source | directory ...\n", argv0);
  exit(USAGE);
}

/* the checker of a type is fsck.TYPE, but for the ones that one program checks, or that it names
 * its own way */
static const struct {
  const char *type, *helper;
} helpers[] = {
    {"ext2", "fsck.ext4"},
    {"ext3", "fsck.ext4"},
    {"vfat", "fsck.fat"},
    {"ufs", "fsck_ffs"},
    {"msdosfs", "fsck_msdosfs"},
};

/* the mount of dir, or with no dir the one of the block device dev, where a kernel gives its files
 * the number of the device; the last one of the table being the one seen, or NULL */
static const struct FilesystemMount *
mounted_at(const struct FilesystemMount *mounts, size_t n, const char *dir, const char *dev)
{
  struct stat node, at;

  if (!dir && (stat(dev, &node) || !S_ISBLK(node.st_mode)))
    return NULL;
  while (n--)
    if (dir ? !strcmp(mounts[n].path, dir)
            : !stat(mounts[n].path, &at) && at.st_dev == node.st_rdev)
      return &mounts[n];
  return NULL;
}

/* after a check of what is mounted read-only the kernel is made to see it as the check left it. the
 * status r, with the bit that asks for a reboot where only one shows the kernel a repair */
static int
reread(const struct FilesystemMount *at, int r)
{
  if (!at || !fstab_has(at->opts, "ro") || (r & (FAILED | SIGNALLED)))
    return r;
  /* a checker that only marks it clean says nothing was repaired: asked either way */
  switch (blockdev_reload(at)) {
    case -1:
      weprintf("%s: the kernel did not read the checked file system again:", at->path);
      return r | FAILED;
    case 1:
      if (r & CORRECTED) {
        weprintf("%s: repaired while mounted: reboot before it is written to\n", at->path);
        return r | REBOOT;
      }
  }
  return r;
}

/* one file system: its source resolved as mount does, its type from the fstab or from what is on
 * the device, and the checker of that type run on it. a type with no checker fails: a check was
 * asked for, and a file system left unchecked would look checked. the passes of -A never reach one
 * with passno 0. dir is the directory the fstab gives it, or NULL: the node the kernel mounted
 * there is the one to check it by, since another name of the same partition may not be opened to
 * write while the kernel holds this one */
static int
check_mounted(
    const char                   *source,
    const char                   *type,
    const char                   *mode,
    const char                   *dir,
    const struct FilesystemMount *mounts,
    size_t                        nmounts
)
{
  const struct FilesystemMount *at = NULL;
  char                          devbuf[4096], typebuf[64], helper[80];
  const char                   *dev, *found;
  struct stat                   st;
  char                         *args[4];
  size_t                        i;
  int                           n = 0, r;

  if (dir)
    at = mounted_at(mounts, nmounts, dir, NULL);
  if (at && !stat(at->source, &st) && (S_ISBLK(st.st_mode) || S_ISCHR(st.st_mode))) {
    dev = at->source;
  } else if (!(dev = blockdev_resolve_source(source, devbuf, sizeof devbuf))) {
    weprintf("%s: no such device\n", source);
    return FAILED;
  }
  if (!dir)
    at = mounted_at(mounts, nmounts, NULL, dev);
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
  r         = wexecvp(helper, args);
  /* what a checker says is its own status; a failure to run it or its end by a signal is not one */
  if (r < 0 || r == 126 || r == 127)
    return FAILED;
  return reread(at, r > 128 ? SIGNALLED : r);
}

/* check_mounted against the table of mounts as it is now */
static int
check(const char *source, const char *type, const char *mode, const char *dir)
{
  struct FilesystemMount *mounts = NULL;
  size_t                  n      = 0;
  int                     r;

  /* with no table the checker claims the device, which refuses a mounted one: the check is safe
   * without it */
  if (fs_get_mounts(&mounts, &n) < 0)
    weprintf("the mounts:");
  r = check_mounted(source, type, mode, dir, mounts, n);
  fs_free_mounts(mounts, n);
  return r;
}

/* a directory named as an argument is checked by its line of the fstab */
static int
check_dir(const char *dir, const char *type, const char *mode)
{
  struct FsTabEntry me;
  FILE             *fp;
  int               r, rc = FAILED;

  if (!(fp = fopen(FSTAB, "r"))) {
    weprintf("open %s:", FSTAB);
    return FAILED;
  }
  memset(&me, 0, sizeof(me));
  while ((r = fstab_next(fp, &me)) == 1) {
    if (!strcmp(me.dir, dir)) {
      rc = check(me.fsname, type ? type : me.type, mode, dir);
      fstab_free(&me);
      break;
    }
    fstab_free(&me);
  }
  if (r < 0)
    weprintf("%s:", FSTAB);
  else if (!r)
    weprintf("%s: not in %s\n", dir, FSTAB);
  fclose(fp);
  return rc;
}

// ?man fsck: check file systems
// ?man arguments: [source | directory ...]
// ?man Fsck runs the checker of the type of each file system on it: fsck.TYPE, or fsck.ext4 for ext2 and
// ?man ext3 and fsck.fat for vfat. The type is the one the fstab gives, or what is on the device. A type with no
// ?man checker is a failure, said once. A directory stands for the file system its line of the fstab names. One that is
// ?man mounted is checked by the node it is mounted from, and after a check under a read-only mount the kernel reads it
// ?man again. With -A it checks every file system of the fstab that has a pass number,
// ?man pass by pass, and a failure of one marked nofail is not counted. The exit status is what the checkers said,
// ?man or them all: 1 when one repaired something, 2 when the repair was under a mount that only a reboot reads again, 4 when one left a fault, 8 for any other failure of one.
int
main(int argc, char *argv[])
{
  const char       *mode = NULL, *type = NULL;
  int               all = 0, noroot = 0, pass, rc = 0, r;
  FILE             *fp;
  struct FsTabEntry me;

  ARGBEGIN
  {
    // ?man -A: Check every file system of /etc/fstab that has a pass number, in the order of the numbers.
    case 'A':
      all = 1;
      break;
    // ?man -R: With -A, leave out the root, which a boot checks on its own before it makes it writable.
    case 'R':
      noroot = 1;
      break;
    // ?man -n: Only look: change nothing.
    case 'n':
      mode = "-n";
      break;
    // ?man -p: Repair what is safe to, say what is not.
    case 'p':
      mode = "-p";
      break;
    // ?man -y: Repair all it can.
    case 'y':
      mode = "-y";
      break;
    // ?man -t type: The type of the file system, when the device does not say.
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
    struct stat st;

    for (; *argv; argv++)
      rc |= !stat(*argv, &st) && S_ISDIR(st.st_mode) ? check_dir(*argv, type, mode)
                                                     : check(*argv, type, mode, NULL);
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
      if (me.passno != pass || fstab_has(me.opts, FSTAB_OPT_NOAUTO)
          || (noroot && !strcmp(me.dir, "/"))) {
        fstab_free(&me);
        continue;
      }
      r = check(me.fsname, me.type, mode, me.dir);
      if ((r & ~(CORRECTED | REBOOT)) && fstab_has(me.opts, FSTAB_OPT_NOFAIL))
        r &= CORRECTED | REBOOT;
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
