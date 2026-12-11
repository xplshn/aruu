/* see LICENSE file for copyright and license details */
#include "../passwd.h"
#include "../util.h"

#include <errno.h>

/* no master.passwd here, or a bsd whose database form is not written yet */
int
pw_mkdb(void)
{
  errno = ENOSYS;
  weprintf("user databases:");
  return -1;
}
