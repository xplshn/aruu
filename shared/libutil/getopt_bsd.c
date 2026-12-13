/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../util.h"

#include <unistd.h>

extern int optreset;

void
getopt_reset(void)
{
  optreset = 1;
  optind   = 1;
}
