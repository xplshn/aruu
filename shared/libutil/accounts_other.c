/* see LICENSE file for copyright and license details */
#include "../accounts.h"

#include <errno.h>

/* where accounts are kept some way not known here */
int
acct_add(const char *name, const char *home, const char *shell, const char *hash, uid_t *uid)
{
  (void)name;
  (void)home;
  (void)shell;
  (void)hash;
  (void)uid;
  errno = ENOSYS;
  return -1;
}

int
acct_remove(const char *name)
{
  (void)name;
  errno = ENOSYS;
  return -1;
}
