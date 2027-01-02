/* see LICENSE file for copyright and license details */
/* the eject and the usb cut of a poweroff go through libcam, built where FEATURE_CAM is 1 in
 * build.cfg (tags.sh picks the file by that feature); the fat libc has no libcam, so box.sh turns
 * the feature off */
#include "../source.h"
#include "../diskutil.h"
#include "../util.h"
#include "aruu_paths.h"

#include <camlib.h>
#include <cam/cam.h>
#include <cam/cam_ccb.h>
#include <cam/scsi/scsi_all.h>
#include <cam/scsi/scsi_message.h>

#include <dev/usb/usb.h>
#include <dev/usb/usb_ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

/* the SIM of a USB disk is named for its bus driver, and the unit of the SIM is the unit of the
 * driver */
#define CAM_SIM_SUFFIX   "-sim"
#define CAM_STOP_TIMEOUT 120000
#define CAM_STOP_RETRIES 1

/* the ugen device a disk is on, as the bus driver says it in its location: ugen=ugen0.2. no ugen is
 * an error with errno ENOENT, which says the disk is not on USB */
static int
usb_ugen_of(const struct cam_device *dev, char *ugen, size_t size)
{
  char        name[128];
  char        loc[256];
  size_t      len = sizeof(loc) - 1;
  size_t      n   = strlen(dev->sim_name);
  const char *at, *end;

  if (n > sizeof(CAM_SIM_SUFFIX) - 1
      && strcmp(dev->sim_name + n - (sizeof(CAM_SIM_SUFFIX) - 1), CAM_SIM_SUFFIX) == 0)
    n -= sizeof(CAM_SIM_SUFFIX) - 1;
  if (n == 0 || n >= sizeof(name) - 16) {
    errno = ENOENT;
    return -1;
  }
  snprintf(
      name,
      sizeof(name),
      "dev.%.*s.%u.%%location",
      (int)n,
      dev->sim_name,
      (unsigned)dev->sim_unit_number
  );
  /* the kernel does not always end the string it gives: the read is one byte short so the end can
   * be set here */
  if (sysctlbyname(name, loc, &len, NULL, 0) < 0)
    return -1;
  loc[len] = '\0';
  at       = strstr(loc, "ugen=");
  if (!at) {
    errno = ENOENT;
    return -1;
  }
  at += sizeof("ugen=") - 1;
  end = strchr(at, ' ');
  n   = end ? (size_t)(end - at) : strlen(at);
  if (n == 0 || n >= size) {
    errno = ENAMETOOLONG;
    return -1;
  }
  memcpy(ugen, at, n);
  ugen[n] = '\0';
  return 0;
}

/* the disk let go of the way camcontrol stop does it: START STOP UNIT with the stop and the eject
 * bits, ordered after the writes queued before it */
static int
cam_stop(struct cam_device *dev)
{
  union ccb *ccb;
  int        rc = -1;

  ccb = cam_getccb(dev);
  if (!ccb)
    return -1;
  scsi_start_stop(
      &ccb->csio,
      CAM_STOP_RETRIES,
      NULL,
      MSG_ORDERED_Q_TAG,
      0,
      1,
      0,
      SSD_FULL_SIZE,
      CAM_STOP_TIMEOUT
  );
  ccb->ccb_h.flags |= CAM_DEV_QFRZDIS;
  if (cam_send_ccb(dev, ccb) < 0)
    goto done;
  if ((ccb->ccb_h.status & CAM_STATUS_MASK) != CAM_REQ_CMP) {
    errno = EIO;
    goto done;
  }
  rc = 0;
done:
  cam_freeccb(ccb);
  return rc;
}

/* the port of the device is cut the way usbconfig power_off cuts it: the ugen control device takes
 * the power mode */
static int
usb_power_off(const char *ugen)
{
  char path[PATH_MAX];
  int  mode = USB_POWER_MODE_OFF;
  int  fd;

  if (snprintf(path, sizeof(path), ARUU_PATH_DEV "/%s", ugen) >= (int)sizeof(path)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  fd = open(path, O_RDWR);
  if (fd < 0)
    return -1;
  if (ioctl(fd, USB_SET_POWER_MODE, &mode) < 0) {
    close(fd);
    return -1;
  }
  return close(fd);
}

int
blockdev_poweroff(const char *disk)
{
  char               path[PATH_MAX];
  char               ugen[32];
  struct cam_device *dev;
  int                have_usb;
  int                rc;

  if (strchr(disk, '/') || disk[0] == '.') {
    errno = EINVAL;
    return -1;
  }
  if (snprintf(path, sizeof(path), ARUU_PATH_DEV "/%s", disk) >= (int)sizeof(path)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  dev = cam_open_device(path, O_RDWR);
  if (!dev)
    return -1;
  /* the bus is asked first: once the disk is let go of it may no longer answer. no ugen with ENOENT
   * is a disk that is not on USB; any other failure is the error of the call */
  if (usb_ugen_of(dev, ugen, sizeof(ugen)) < 0) {
    if (errno != ENOENT) {
      cam_close_device(dev);
      return -1;
    }
    have_usb = 0;
  } else
    have_usb = 1;
  sync();
  rc = cam_stop(dev);
  cam_close_device(dev);
  if (rc < 0 || !have_usb)
    return rc;
  return usb_power_off(ugen);
}
