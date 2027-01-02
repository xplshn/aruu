/* see LICENSE file for copyright and license details */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "session.h"
#include "sysinfo.h"
#include "util.h"

static int
count_user(const struct SessionEntry *e, void *arg)
{
  if (e->login)
    ++*(int *)arg;
  return 0;
}

static void
usage(void)
{
  eprintf("usage: %s\n", argv0);
}

// ?man uptime: show system uptime
// ?man Display how long the system has been running and load averages.
int
main(int argc, char *argv[])
{
  long         uptime;
  double       loads[3];
  time_t       tmptime;
  struct tm   *now;
  unsigned int days, hours, minutes;
  int          nusers = 0;

  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND;

  if (argc)
    usage();

  if (get_uptime(&uptime) < 0)
    eprintf("get_uptime:");
  if (get_loads(loads) < 0)
    eprintf("get_loads:");

  time(&tmptime);
  now = localtime(&tmptime);
  printf(" %02d:%02d:%02d up ", now->tm_hour, now->tm_min, now->tm_sec);

  uptime /= 60;
  minutes = uptime % 60;
  uptime /= 60;
  hours = uptime % 24;
  days  = uptime / 24;
  if (days)
    printf("%d day%s, ", days, days != 1 ? "s" : "");
  if (hours)
    printf("%2d:%02d, ", hours, minutes);
  else
    printf("%d min, ", minutes);

  if (session_each(UTMP_PATH, count_user, &nusers) == 0)
    printf(" %d user%s, ", nusers, nusers != 1 ? "s" : "");

  printf(" load average: %.02f, %.02f, %.02f\n", loads[0], loads[1], loads[2]);

  if (fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>"))
    return 1;

  return 0;
}
