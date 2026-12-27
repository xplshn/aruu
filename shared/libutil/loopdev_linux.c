/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../loopdev.h"
#include "../aruu_paths.h"
#include "../util.h"

#include <linux/loop.h>
#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int
loopdev_attach(const char *file, const char *want, int *readonly, char *dev, size_t devsiz)
{
  struct loop_info64 info;
  int                ffd, lfd = -1, ctl, n, mode = *readonly ? O_RDONLY : O_RDWR;

  ffd = open(file, mode);
  if (ffd < 0 && mode == O_RDWR && (errno == EROFS || errno == EACCES || errno == EPERM)) {
    mode = O_RDONLY;
    ffd  = open(file, mode);
  }
  if (ffd < 0) {
    weprintf("open %s:", file);
    return -1;
  }
  if (mode == O_RDONLY)
    *readonly = 1;

  for (;;) {
    if (want) {
      estrlcpy(dev, want, devsiz);
    } else {
      if ((ctl = open(ARUU_LINUX_PATH_LOOP_CONTROL, O_RDWR)) < 0) {
        weprintf("open %s:", ARUU_LINUX_PATH_LOOP_CONTROL);
        break;
      }
      n = ioctl(ctl, LOOP_CTL_GET_FREE);
      close(ctl);
      if (n < 0) {
        weprintf("no free loop device:");
        break;
      }
      snprintf(dev, devsiz, "%s%d", ARUU_LINUX_PATH_LOOP, n);
    }
    if ((lfd = open(dev, mode)) < 0) {
      weprintf("open %s:", dev);
      break;
    }
    if (ioctl(lfd, LOOP_SET_FD, ffd) == 0)
      break;
    /* another process took it between the two */
    if (errno != EBUSY || want) {
      weprintf("%s: attaching %s:", dev, file);
      close(lfd);
      lfd = -1;
      break;
    }
    close(lfd);
    lfd = -1;
  }
  close(ffd);
  if (lfd < 0)
    return -1;

  memset(&info, 0, sizeof(info));
  info.lo_flags = LO_FLAGS_AUTOCLEAR;
  strncpy((char *)info.lo_file_name, file, sizeof(info.lo_file_name) - 1);
  if (ioctl(lfd, LOOP_SET_STATUS64, &info) < 0) {
    weprintf("%s: setting it up:", dev);
    ioctl(lfd, LOOP_CLR_FD);
    close(lfd);
    return -1;
  }
  return lfd;
}

/* it was made to be cleared at its last close, which the unmount is */
int
loopdev_release(const char *dev)
{
  (void)dev;
  return 0;
}

int
loopdev_behind(const char *target, char *dev, size_t size)
{
  (void)target;
  (void)dev;
  (void)size;
  return 0;
}
