/* see LICENSE file for copyright and license details */

#include <sys/utsname.h>

#include <stdio.h>

#include "util.h"

// a system with a name of its own sets what goes before the kernels in what -o says
#ifndef ARUU_OS_PREFIX
#define ARUU_OS_PREFIX ""
#endif

static void
usage(void)
{
  eprintf("usage: %s [-amnoprsv]\n", argv0);
}

// ?man uname: print system info
// ?man Display system hostname, kernel name, release, and architecture.
int
main(int argc, char *argv[])
{
  struct utsname u;
  int            mflag = 0, nflag = 0, pflag = 0, rflag = 0, sflag = 0, vflag = 0, oflag = 0;

  ARGBEGIN
  {
    // ?man -a: Print all of -m, -n, -o, -r, -s and -v.
    case 'a':
      mflag = nflag = oflag = rflag = sflag = vflag = 1;
      break;
    // ?man -m: Print the machine.
    case 'm':
      mflag = 1;
      break;
    // ?man -n: Print the host name.
    case 'n':
      nflag = 1;
      break;
    // ?man -o: Print the operating system name.
    case 'o':
      oflag = 1;
      break;
    // ?man -p: Print the processor architecture.
    case 'p':
      pflag = 1;
      break;
    // ?man -r: Print the kernel release.
    case 'r':
      rflag = 1;
      break;
    // ?man -s: Print the kernel name.
    case 's':
      sflag = 1;
      break;
    // ?man -v: Print the kernel version.
    case 'v':
      vflag = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc)
    usage();

  if (uname(&u) < 0)
    eprintf("uname:");

  if (sflag || !(nflag || rflag || vflag || mflag || pflag || oflag))
    putword(stdout, u.sysname);
  if (nflag)
    putword(stdout, u.nodename);
  if (rflag)
    putword(stdout, u.release);
  if (vflag)
    putword(stdout, u.version);
  if (mflag)
    putword(stdout, u.machine);
  // asked for by config.guess on a bsd. uname(3) names the machine alone, which is the processor on
  // the ones built here
  if (pflag)
    putword(stdout, u.machine);
  // the kernel is asked, so one program says the right name on each it runs on
  if (oflag) {
    char os[sizeof(ARUU_OS_PREFIX) + sizeof(u.sysname)];

    snprintf(os, sizeof(os), "%s%s", ARUU_OS_PREFIX, u.sysname);
    putword(stdout, os);
  }
  putchar('\n');

  return fshut(stdout, "<stdout>");
}
