/* see LICENSE file for copyright and license details */
#include "../util.h"

#include <unistd.h>

/* the one reset posix names */
void
getopt_reset(void)
{
  optind = 1;
}
