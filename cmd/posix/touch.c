/* see LICENSE file for copyright and license details */

#if FEATURE_TOUCH_EXT
#include "xsi.h"
#endif
#include <sys/stat.h>

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "util.h"
#include "noreturn.h"

static int             aflag;
static int             cflag;
static int             mflag;
static struct timespec times[2] = {{.tv_nsec = UTIME_NOW}};

static void
touch(const char *file)
{
  int fd, ret;

  if (utimensat(AT_FDCWD, file, times, 0) == 0)
    return;
  if (errno != ENOENT)
    eprintf("utimensat %s:", file);
  if (cflag)
    return;
  if ((fd = open(file, O_WRONLY | O_CREAT, 0666)) < 0)
    eprintf("open %s:", file);
  ret = futimens(fd, times);
  close(fd);
  if (ret < 0)
    eprintf("futimens %s:", file);
}

// the operand of -t: [[cc]yy]mmddhhmm[.ss], a time of this zone
static time_t
parsetime(const char *str)
{
  time_t      now;
  struct tm  *cur, t = {0};
  const char *format = NULL, *end;

  if ((now = time(NULL)) == -1)
    eprintf("time:");
  if (!(cur = localtime(&now)))
    eprintf("localtime:");
  t.tm_isdst = -1;

  switch (strlen(str)) {
    case 8:
      t.tm_year = cur->tm_year;
      format    = "%m%d%H%M";
      break;
    case 10:
      format = "%y%m%d%H%M";
      break;
    case 11:
      t.tm_year = cur->tm_year;
      format    = "%m%d%H%M.%S";
      break;
    case 12:
      format = "%Y%m%d%H%M";
      break;
    case 13:
      format = "%y%m%d%H%M.%S";
      break;
    case 15:
      format = "%Y%m%d%H%M.%S";
      break;
    default:
      eprintf("invalid time %s\n", str);
  }

  if (!(end = strptime(str, format, &t)) || *end)
    eprintf("invalid time %s\n", str);

  return mktime(&t);
}

// the operand of -d: yyyy-mm-ddThh:mm:ss[.frac][Z], where a space may stand for the T and a comma
// for the period
static struct timespec
parsedate(const char *str)
{
  struct tm       t    = {.tm_isdst = -1};
  struct timespec ts   = {0};
  long            unit = 1000000000L;
  const char     *p;

  if (!(p = strptime(str, "%Y-%m-%d", &t)) || (*p != 'T' && *p != ' ')
      || !(p = strptime(p + 1, "%H:%M:%S", &t)))
    eprintf("invalid date %s\n", str);
  if (*p == '.' || *p == ',') {
    if (!isdigit((unsigned char)*++p))
      eprintf("invalid date %s\n", str);
    for (; isdigit((unsigned char)*p); p++) {
      unit /= 10;
      ts.tv_nsec += (*p - '0') * unit;
    }
  }
  if (*p == 'Z') {
    ts.tv_sec = timegm(&t);
    p++;
  } else {
    ts.tv_sec = mktime(&t);
  }
  if (*p)
    eprintf("invalid date %s\n", str);

  return ts;
}

static noreturn void
usage(void)
{
  eprintf(
      "usage: %s [-acm] [-d time | -r ref_file | -t time | -T time] "
      "file ...\n",
      argv0
  );
}

// ?man touch: change file timestamps
// ?man Update the access and modification times of files.
int
main(int argc, char *argv[])
{
  struct stat st;
  char       *ref = NULL;

  ARGBEGIN
  {
    // ?man -a: Change the access time.
    case 'a':
      aflag = 1;
      break;
    // ?man -c: Do not create a file which is not there.
    case 'c':
      cflag = 1;
      break;
    // ?man -d str: The time as a date.
    case 'd':
      times[0] = parsedate(EARGF(usage()));
      break;
    // ?man -t str: The time as digits.
    case 't':
      times[0].tv_sec  = parsetime(EARGF(usage()));
      times[0].tv_nsec = 0;
      break;
    // ?man -m: Change the modification time.
    case 'm':
      mflag = 1;
      break;
    // ?man -r file: Take the times of this file.
    case 'r':
      ref = EARGF(usage());
      if (stat(ref, &st) < 0)
        eprintf("stat '%s':", ref);
      times[0] = st.st_atim;
      times[1] = st.st_mtim;
      break;
    // ?man -T seconds: Set this time, in seconds since 1970.
    case 'T':
      times[0].tv_sec  = estrtonum(EARGF(usage()), 0, LLONG_MAX);
      times[0].tv_nsec = 0;
      break;
    default:
      usage();
  }
  ARGEND

  if (!argc)
    usage();
  if (!aflag && !mflag)
    aflag = mflag = 1;
  if (!ref)
    times[1] = times[0];
  if (!aflag)
    times[0].tv_nsec = UTIME_OMIT;
  if (!mflag)
    times[1].tv_nsec = UTIME_OMIT;

  for (; *argv; argc--, argv++)
    touch(*argv);

  return 0;
}
