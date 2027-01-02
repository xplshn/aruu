/* see LICENSE file for copyright and license details */
/* a person is a line of passwd, shadow and group: the libc of every system here (musl) reads them
 * as text */
#include "../source.h"
#include "../accounts.h"
#include "../aruu_paths.h"
#include "accounts_file.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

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
  /* the group and the password first: a person is there once passwd says so */
  snprintf(line, sizeof(line), "%s:x:%ld:", name, id);
  if (acct_rewrite(ARUU_PATH_GROUP, NULL, NULL, line) < 0)
    return -1;
  snprintf(line, sizeof(line), "%s:%s:%ld:0:99999:7:::", name, hash, (long)(time(NULL) / 86400));
  if (acct_rewrite(ARUU_PATH_SHADOW, NULL, NULL, line) < 0)
    return -1;
  snprintf(line, sizeof(line), "%s:x:%ld:%ld::%s:%s", name, id, id, home, shell);
  if (acct_rewrite(ARUU_PATH_PASSWD, NULL, NULL, line) < 0)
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
  /* passwd first: a person is gone once passwd says so */
  if (acct_rewrite(ARUU_PATH_PASSWD, acct_drop, (void *)name, NULL) < 0
      || acct_rewrite(ARUU_PATH_SHADOW, acct_drop, (void *)name, NULL) < 0
      || acct_rewrite(ARUU_PATH_GROUP, acct_drop, (void *)name, NULL) < 0)
    return -1;
  return acct_rewrite(ARUU_PATH_GROUP, acct_members, &m, NULL);
}
