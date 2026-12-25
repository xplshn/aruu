/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../aruu_paths.h"
#include "../rtc.h"

#include <linux/rtc.h>
#include <sys/ioctl.h>
#include <sys/time.h>

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

const char *
rtc_node(void)
{
  return ARUU_LINUX_PATH_RTC;
}

static int
request(const char *dev, int mode, unsigned long what, struct rtc_time *rt)
{
  int fd, r, e;

  if ((fd = open(dev ? dev : rtc_node(), mode)) < 0)
    return -1;
  r = ioctl(fd, what, rt);
  e = errno;
  close(fd);
  errno = e;
  return r < 0 ? -1 : 0;
}

int
rtc_read(const char *dev, struct tm *utc)
{
  struct rtc_time rt;

  memset(&rt, 0, sizeof(rt));
  if (request(dev, O_RDONLY, RTC_RD_TIME, &rt) < 0)
    return -1;
  memset(utc, 0, sizeof(*utc));
  utc->tm_sec  = rt.tm_sec;
  utc->tm_min  = rt.tm_min;
  utc->tm_hour = rt.tm_hour;
  utc->tm_mday = rt.tm_mday;
  utc->tm_mon  = rt.tm_mon;
  utc->tm_year = rt.tm_year;
  utc->tm_wday = rt.tm_wday;
  utc->tm_yday = rt.tm_yday;
  return 0;
}

int
rtc_store(const char *dev)
{
  struct rtc_time rt;
  struct timeval  tv;
  struct tm       tm;

  if (gettimeofday(&tv, NULL) < 0 || !gmtime_r(&tv.tv_sec, &tm))
    return -1;
  memset(&rt, 0, sizeof(rt));
  rt.tm_sec  = tm.tm_sec;
  rt.tm_min  = tm.tm_min;
  rt.tm_hour = tm.tm_hour;
  rt.tm_mday = tm.tm_mday;
  rt.tm_mon  = tm.tm_mon;
  rt.tm_year = tm.tm_year;
  rt.tm_wday = tm.tm_wday;
  rt.tm_yday = tm.tm_yday;
  return request(dev, O_WRONLY, RTC_SET_TIME, &rt);
}
