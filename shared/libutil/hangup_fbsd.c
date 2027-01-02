/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

#include "../source.h" /* revoke */
#include "../util.h"

#include <unistd.h>

/* a line another session holds cannot be taken: revoking it takes it from every one */
int
ttyhangup(const char *tty)
{
  return revoke(tty);
}
