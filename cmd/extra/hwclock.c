/* see LICENSE file for copyright and license details */

#include "source.h"

#include <sys/time.h>

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include "rtc.h"
#include "util.h"

/* the clock is in utc, which TZ says to mktime */
static time_t
readrtc(const char *dev)
{
  struct tm tm;
  time_t    t;

  if (rtc_read(dev, &tm) < 0)
    eprintf("reading %s:", dev ? dev : rtc_node());
  if ((t = mktime(&tm)) == (time_t)-1)
    eprintf("%s: the clock holds no time\n", dev ? dev : rtc_node());
  return t;
}

static void
usage(void)
{
  eprintf("usage: %s [-rsw] [-u] [dev]\n", argv0);
}

// ?man hwclock: query or set the hardware clock
// ?man arguments: dev
// ?man View or adjust the hardware real time clock.
int
main(int argc, char *argv[])
{
  struct timeval tv  = {0};
  char          *dev = NULL;
  time_t         t;
  int            rflag = 0;
  int            sflag = 0;
  int            wflag = 0;

  ARGBEGIN
  {
    // ?man -r: Show the time of the clock.
    case 'r':
      rflag = 1;
      break;
    // ?man -s: Set the system time from the clock.
    case 's':
      sflag = 1;
      break;
    // ?man -w: Write the system time to the clock.
    case 'w':
      wflag = 1;
      break;
    // ?man -u: The clock is in utc, which it is always taken to be.
    case 'u':
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc > 1)
    usage();
  else if (argc == 1)
    dev = argv[0];

  if (rflag + sflag + wflag != 1)
    eprintf("missing or incompatible function\n");

  setenv("TZ", "UTC0", 1);
  tzset();

  if (rflag) {
    t = readrtc(dev);
    printf("%s", asctime(localtime(&t)));
  } else if (sflag) {
    tv.tv_sec = readrtc(dev);
    if (settimeofday(&tv, NULL) < 0)
      eprintf("settimeofday:");
  } else if (rtc_store(dev) < 0) {
    eprintf("writing %s:", dev ? dev : rtc_node());
  }

  return 0;
}
