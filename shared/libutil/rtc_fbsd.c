/* see LICENSE file for copyright and license details */
/* the kernel keeps the clock of the machine itself: it sets its time from it at boot and writes it
 * whenever the time is set. only the runtime services of a uefi machine let a program read it back
 */
#include "../source.h"
#include "../aruu_paths.h"
#include "../rtc.h"

#include <sys/types.h>
#include <sys/efiio.h>
#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

const char *
rtc_node(void)
{
  return ARUU_FBSD_PATH_EFI;
}

static int
request(const char *dev, int mode, unsigned long what, struct efi_tm *et)
{
  int fd, r, e;

  if ((fd = open(dev ? dev : rtc_node(), mode)) < 0)
    return -1;
  r = ioctl(fd, what, et);
  e = errno;
  close(fd);
  errno = e;
  return r < 0 ? -1 : 0;
}

int
rtc_read(const char *dev, struct tm *utc)
{
  struct efi_tm et;

  memset(&et, 0, sizeof(et));
  if (request(dev, O_RDONLY, EFIIOC_GET_TIME, &et) < 0)
    return -1;
  memset(utc, 0, sizeof(*utc));
  utc->tm_sec  = et.tm_sec;
  utc->tm_min  = et.tm_min;
  utc->tm_hour = et.tm_hour;
  utc->tm_mday = et.tm_mday;
  utc->tm_mon  = et.tm_mon - 1;
  utc->tm_year = et.tm_year - 1900;
  return 0;
}

/* setting the time to what it is writes the clock, on a machine with uefi or without. a node asked
 * for by name is written through its own call */
int
rtc_store(const char *dev)
{
  struct timespec ts;
  struct efi_tm   et;
  struct tm       tm;

  if (clock_gettime(CLOCK_REALTIME, &ts) < 0)
    return -1;
  if (!dev)
    return clock_settime(CLOCK_REALTIME, &ts);
  if (!gmtime_r(&ts.tv_sec, &tm))
    return -1;
  memset(&et, 0, sizeof(et));
  et.tm_sec  = tm.tm_sec;
  et.tm_min  = tm.tm_min;
  et.tm_hour = tm.tm_hour;
  et.tm_mday = tm.tm_mday;
  et.tm_mon  = tm.tm_mon + 1;
  et.tm_year = tm.tm_year + 1900;
  return request(dev, O_WRONLY, EFIIOC_SET_TIME, &et);
}
