/* see LICENSE file for copyright and license details */
#include "../source.h" /* getdelim */
#include "../diskutil.h"
#include "../filesystem.h"
#include "../fstab.h"

#include "../util.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* the kernel refuses a writable claim on a mounted block device */
int
blockdev_claim_flags(void)
{
  return O_EXCL;
}

/* a claim refuses a mounted device, and a boot checks the root while it is
 * mounted read-only: no claim then, and one when dev is mounted nowhere or
 * written to, which the open then refuses */
int
blockdev_check_flags(const char *dev)
{
  struct FilesystemMount *mounts;
  struct stat             st, at;
  size_t                  n, i;
  int                     flags = O_EXCL;

  if (stat(dev, &st) < 0 || !S_ISBLK(st.st_mode) || fs_get_mounts(&mounts, &n) < 0)
    return flags;
  for (i = 0; i < n; i++) {
    if (stat(mounts[i].path, &at) < 0 || at.st_dev != st.st_rdev)
      continue;
    if (!fstab_has(mounts[i].opts, "ro")) {
      flags = O_EXCL;
      break;
    }
    flags = 0;
  }
  fs_free_mounts(mounts, n);
  return flags;
}

/* sysfs exposes the backing path of each attached loop, including unmounted ones. */
void
blockdev_check_loop(const struct stat *target, const char *name)
{
  struct dirent *de;
  struct stat    st;
  char           entry[PATH_MAX], *path = NULL;
  size_t         cap = 0;
  ssize_t        n;
  DIR           *dir;
  FILE          *f;

  dir = opendir(ARUU_LINUX_PATH_SYS_BLOCK);
  if (!dir) {
    if (errno == ENOENT)
      return;
    eprintf("%s:", ARUU_LINUX_PATH_SYS_BLOCK);
  }
  for (;;) {
    errno = 0;
    if (!(de = readdir(dir))) {
      if (errno)
        eprintf("%s:", ARUU_LINUX_PATH_SYS_BLOCK);
      break;
    }
    if (strncmp(de->d_name, "loop", 4))
      continue;
    if (snprintf(
            entry, sizeof entry, "%s/%s/loop/backing_file", ARUU_LINUX_PATH_SYS_BLOCK, de->d_name
        )
        >= (int)sizeof entry)
      eprintf("%s: loop path too long\n", name);
    if (!(f = fopen(entry, "r"))) {
      if (errno == ENOENT)
        continue;
      eprintf("%s:", entry);
    }
    n = getdelim(&path, &cap, '\0', f);
    if (n < 0 && !feof(f))
      eprintf("%s:", entry);
    fclose(f);
    if (n > 0 && path[n - 1] == '\n')
      path[n - 1] = '\0';
    if (n > 0 && stat(path, &st) == 0 && st.st_dev == target->st_dev && st.st_ino == target->st_ino)
      eprintf("%s: attached to a loop device\n", name);
  }
  free(path);
  closedir(dir);
}
