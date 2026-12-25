/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"
#include "../util.h"
#include "aruu_paths.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int
sys_write1(const char *path)
{
  int fd, n;

  if ((fd = open(path, O_WRONLY)) < 0)
    return -1;
  n = write(fd, "1", 1);
  close(fd);
  return n == 1 ? 0 : -1;
}

/* the USB device a disk hangs from: the nearest folder above it in sysfs
 * that has an idVendor, as a device has and its interfaces do not */
static int
usb_parent(const char *real, char *out, size_t n)
{
  char  path[PATH_MAX];
  char *slash;

  strlcpy(out, real, n);
  while ((slash = strrchr(out, '/')) && slash != out) {
    *slash = '\0';
    snprintf(path, sizeof(path), "%s/idVendor", out);
    if (access(path, F_OK) == 0)
      return 0;
  }
  return -1;
}

int
blockdev_poweroff(const char *disk)
{
  char path[PATH_MAX];
  char real[PATH_MAX];
  char usb[PATH_MAX];
  int  have_usb;

  if (strchr(disk, '/') || disk[0] == '.') {
    errno = EINVAL;
    return -1;
  }
  snprintf(path, sizeof(path), ARUU_LINUX_PATH_SYS_BLOCK "/%s", disk);
  if (!realpath(path, real))
    return -1;
  /* found before the disk is let go, which takes its sysfs folders away */
  have_usb = usb_parent(real, usb, sizeof(usb)) == 0;
  sync();
  /* the disk let go of: the kernel flushes its cache and forgets it */
  snprintf(path, sizeof(path), ARUU_LINUX_PATH_SYS_BLOCK "/%s/device/delete", disk);
  if (sys_write1(path) < 0 && !have_usb)
    return -1;
  if (!have_usb)
    return 0;
  /* the port cuts the power of the unit, as a hub does for a device it removes */
  if (snprintf(path, sizeof(path), "%s/remove", usb) >= (int)sizeof(path)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  return sys_write1(path);
}
