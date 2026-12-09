/* see LICENSE file for copyright and license details */
#include "../passwd.h"

#include <errno.h>
#include <stddef.h>

/* no shadow file: the hash is the one the passwd entry holds */
char *
pw_shadow_hash(const char *name)
{
  (void)name;
  errno = 0;
  return NULL;
}

int
pw_shadow_update(const char *name, const char *newhash)
{
  (void)name;
  (void)newhash;
  return 1;
}
