/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

/* mount with MS_MOVE is a linux interface: pmusl declares it only under this gate, which the file
 * asks for before its includes */
#define _KERNEL_INTERFACES 1

#if FEATURE_SWITCH_ROOT_EXT
#include "source.h"
#endif
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/vfs.h>

#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util.h"
#include "wexec.h"

#define RAMFS_MAGIC 0x858458f6 /* some random number */
#define TMPFS_MAGIC 0x01021994

static void
delete_content(const char *dir, dev_t curdevice)
{
  char           path[PATH_MAX];
  DIR           *d;
  struct stat    st;
  struct dirent *dent;

  /* dont dive into other filesystems */
  if (lstat(dir, &st) < 0 || st.st_dev != curdevice)
    return;
  if (!(d = opendir(dir)))
    return;
  while ((dent = readdir(d))) {
    if (strcmp(dent->d_name, ".") == 0 || strcmp(dent->d_name, "..") == 0)
      continue;

    /* build path and dive deeper */
    if (strlcpy(path, dir, sizeof(path)) >= sizeof(path))
      eprintf("path too long\n");
    if (path[strlen(path) - 1] != '/')
      if (strlcat(path, "/", sizeof(path)) >= sizeof(path))
        eprintf("path too long\n");
    if (strlcat(path, dent->d_name, sizeof(path)) >= sizeof(path))
      eprintf("path too long\n");

    if (lstat(path, &st) < 0)
      weprintf("lstat %s:", path);

    /* a mount point stays: it is another filesystem and the new root may be one of them */
    if (S_ISDIR(st.st_mode) && st.st_dev != curdevice)
      continue;

    if (S_ISDIR(st.st_mode)) {
      delete_content(path, curdevice);
      if (rmdir(path) < 0)
        weprintf("rmdir %s:", path);
    } else {
      if (unlink(path) < 0)
        weprintf("unlink %s:", path);
    }
  }
  closedir(d);
}

static void
usage(void)
{
  eprintf("usage: %s [-c console] [newroot] [init] (PID 1)\n", argv0);
}

// ?man switch_root: switch to another root filesystem
// ?man arguments: newroot [init] (PID 1)
// ?man Switch to another filesystem as the root of the mount tree.
int
main(int argc, char *argv[])
{
  char         *console = NULL;
  dev_t         curdev;
  struct stat   st;
  struct statfs stfs;

  ARGBEGIN
  {
    // ?man -c console: Use this terminal as the console of the new root.
    case 'c':
      console = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND;

  /* check number of args and if we are PID 1 */
  if (argc != 2 || getpid() != 1)
    usage();

  /* chdir to newroot and make sure its a different fs */
  if (chdir(argv[0]))
    eprintf("chdir %s:", argv[0]);

  if (stat("/", &st))
    eprintf("stat %s:", "/");

  curdev = st.st_dev;
  if (stat(".", &st))
    eprintf("stat %s:", ".");
  if (st.st_dev == curdev)
    usage();

  /* avoids trouble with real filesystems */
  if (stat("/init", &st) || !S_ISREG(st.st_mode))
    eprintf("/init is not a regular file\n");

  statfs("/", &stfs);
  if ((unsigned)stfs.f_type != RAMFS_MAGIC && (unsigned)stfs.f_type != TMPFS_MAGIC)
    eprintf("current filesystem is not a RAMFS or TMPFS\n");

  /* wipe / */
  delete_content("/", curdev);

  /* overmount / with newroot and chroot into it */
  if (mount(".", "/", NULL, MS_MOVE, NULL))
    eprintf("mount %s:", ".");

  if (chroot("."))
    eprintf("chroot failed\n");

  /* if -c is set, redirect stdin/stdout/stderr to console */
  if (console) {
    close(0);
    if (open(console, O_RDWR) == -1)
      eprintf("open %s:", console);
    dup2(0, 1);
    dup2(0, 2);
  }

  /* execute init */
  wexecv_self(argv[1], argv);
  eprintf("can't execute '%s':", argv[1]);
  return 1;
}
