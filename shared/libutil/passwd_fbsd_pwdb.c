/* see LICENSE file for copyright and license details */
#include "../passwd.h"
#include "../aruu_paths.h"
#include "../util.h"
#include "../wexec.h"

#include <errno.h>
#include <libutil.h>
#include <pwd.h>
#include <stddef.h>

/* pw_mkdb(3) runs this, and it is run here directly: the libutil call names no
 * master file in this libc and fails on every argument */
#define PWD_MKDB ARUU_PATH_USR_SBIN "/pwd_mkdb"

/* the hash is not in a shadow file here: master.passwd holds it, and the libc reads it through
 * pwd.db. an update takes the lock the system tools take, rewrites the master file, and rebuilds
 * the database for the user */
char *
pw_shadow_hash(const char *name)
{
  struct passwd *pw;

  errno = 0;
  pw    = getpwnam(name);
  return pw ? pw->pw_passwd : NULL;
}

int
pw_shadow_update(const char *name, const char *newhash)
{
  char *const argv[] = {PWD_MKDB, "-p", "-u", (char *)name, ARUU_PATH_MASTER_PASSWD, NULL};
  int         r;

  errno = 0;
  if (!getpwnam(name)) {
    weprintf("%s: no such user\n", name);
    return -1;
  }
  if (pw_init(NULL, NULL) < 0) {
    weprintf("pw_init %s:", ARUU_PATH_MASTER_PASSWD);
    return -1;
  }
  if (pw_lock() < 0) {
    weprintf("pw_lock %s:", ARUU_PATH_MASTER_PASSWD);
    pw_fini();
    return -1;
  }
  if (pw_update_file(ARUU_PATH_MASTER_PASSWD, name, newhash) < 0) {
    pw_fini();
    return -1;
  }
  /* pwd_mkdb takes the same lock to read the master file, so it runs after
   * the lock is let go, or it waits for this process forever */
  pw_fini();
  r = wexecv(PWD_MKDB, argv);
  if (r != 0) {
    if (r > 0)
      weprintf("%s %s: failed, the database is not rebuilt\n", PWD_MKDB, name);
    return -1;
  }
  return 0;
}
