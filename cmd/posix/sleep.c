/* see LICENSE file for copyright and license details */

#include <errno.h>
#include <time.h>

#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s num\n", argv0);
}

// ?man sleep: delay for a duration
// ?man arguments: num
// ?man Pause execution for a specified amount of time, which may have a fraction.
int
main(int argc, char *argv[])
{
  struct timespec ts;
  double          seconds;

  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND

  if (argc != 1)
    usage();

  seconds = estrtod(argv[0]);
  if (!(seconds >= 0))
    eprintf("%s: not a duration\n", argv[0]);
  ts.tv_sec  = (time_t)seconds;
  ts.tv_nsec = (long)((seconds - (double)ts.tv_sec) * 1e9);
  // a signal that is handled returns early with what is left
  while (nanosleep(&ts, &ts) == -1 && errno == EINTR)
    ;

  return 0;
}
