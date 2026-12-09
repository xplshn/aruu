/* see LICENSE file for copyright and license details */
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE /* getdelim */
#endif
#include "../diskutil.h"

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
