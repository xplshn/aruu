/* see LICENSE file for copyright and license details */

#include <stdio.h>
#include <stdlib.h>

#include "sysinfo.h"
#include "util.h"

static unsigned int mem_unit = 1;
static unsigned int unit_shift;

static unsigned long long
scale(unsigned long long v)
{
  return (v * mem_unit) >> unit_shift;
}

static void
usage(void)
{
  eprintf("usage: %s [-bkmg]\n", argv0);
}

// ?man free: display memory usage
// ?man Display the amount of free and used memory in the system.
int
main(int argc, char *argv[])
{
  struct MemInfo mi;

  ARGBEGIN
  {
    // ?man -b: Specify block size or base directory.
    case 'b':
      unit_shift = 0;
      break;
    // ?man -k: Specify option flag.
    case 'k':
      unit_shift = 10;
      break;
    // ?man -m: Specify mode or limit.
    case 'm':
      unit_shift = 20;
      break;
    // ?man -g: Specify option flag.
    case 'g':
      unit_shift = 30;
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc)
    usage();

  if (get_meminfo(&mi) < 0)
    eprintf("get_meminfo:");

  printf("     %13s%13s%13s%13s%13s%13s\n", "total", "used", "free", "shared", "buffers", "cached");
  printf("Mem: ");
  printf(
      "%13llu%13llu%13llu%13llu%13llu%13llu\n",
      scale(mi.total),
      scale(mi.total - mi.free),
      scale(mi.free),
      scale(mi.shared),
      scale(mi.buffers),
      scale(mi.cached)
  );
  /* what programs hold, and what they could still have */
  printf("-/+ buffers/cache:");
  printf("%13llu%13llu\n", scale(mi.total - mi.available), scale(mi.available));
  printf("Swap:");
  printf(
      "%13llu%13llu%13llu\n",
      scale(mi.totalswap),
      scale(mi.totalswap - mi.freeswap),
      scale(mi.freeswap)
  );

  if (fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>"))
    return 1;

  return 0;
}
