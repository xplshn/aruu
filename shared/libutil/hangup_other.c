/* see LICENSE file for copyright and license details */
#include "../util.h"

/* a kernel with no backend: the line is used as it is */
int
ttyhangup(const char *tty)
{
  (void)tty;
  return 0;
}
