/* see LICENSE file for copyright and license details */
/* a bsd keeps a person in master.passwd, of which pwd_mkdb writes passwd and the databases the libc reads */
#include "../source.h"
#include "../accounts.h"
#include "../passwd.h"
#include "../paths.h"
#include "accounts_file.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

int
acct_add(const char *name, const char *home, const char *shell, const char *hash, uid_t *uid)
{
  char line[LINE_MAX_ACCT];
  long id;

  if (!acct_valid_name(name) || strchr(home, ':') || strchr(shell, ':') || strchr(hash, ':')) {
    errno = EINVAL;
    return -1;
  }
  if (acct_has(ARUU_PATH_PASSWD, name) || acct_has(ARUU_PATH_GROUP, name)) {
    errno = EEXIST;
    return -1;
  }
  if ((id = acct_free_id()) < 0) {
    errno = ENOSPC;
    return -1;
  }
  /* the group first: a person is there once the databases say so */
  snprintf(line, sizeof(line), "%s:*:%ld:", name, id);
  if (acct_rewrite(ARUU_PATH_GROUP, NULL, NULL, line) < 0)
    return -1;
  /* name, hash, uid, gid, class, change, expire, gecos, home, shell */
  snprintf(line, sizeof(line), "%s:%s:%ld:%ld::0:0::%s:%s", name, hash, id, id, home, shell);
  if (acct_rewrite(ARUU_BSD_PATH_MASTER_PASSWD, NULL, NULL, line) < 0 || pw_mkdb() < 0)
    return -1;
  if (uid)
    *uid = (uid_t)id;
  return 0;
}

int
acct_remove(const char *name)
{
  struct membership m = {NULL, name, 0};

  if (!acct_valid_name(name) || !acct_has(ARUU_PATH_PASSWD, name)) {
    errno = ENOENT;
    return -1;
  }
  if (acct_rewrite(ARUU_BSD_PATH_MASTER_PASSWD, acct_drop, (void *)name, NULL) < 0 || pw_mkdb() < 0
      || acct_rewrite(ARUU_PATH_GROUP, acct_drop, (void *)name, NULL) < 0)
    return -1;
  return acct_rewrite(ARUU_PATH_GROUP, acct_members, &m, NULL);
}
