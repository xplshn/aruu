/* see LICENSE file for copyright and license details */
#include "../rtc.h"

#include <errno.h>

const char *
rtc_node(void)
{
  return "the clock of the machine";
}

int
rtc_read(const char *dev, struct tm *utc)
{
  (void)dev;
  (void)utc;
  errno = ENOTSUP;
  return -1;
}

int
rtc_store(const char *dev)
{
  (void)dev;
  errno = ENOTSUP;
  return -1;
}
