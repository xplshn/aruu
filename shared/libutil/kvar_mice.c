/* see LICENSE file for copyright and license details */
/* the tree is the kernel's own, and the libc reads it for the kernel the program runs on */
#include "../source.h"
#include "../kvar.h"
#include "../util.h"

#include <sys/kvar.h>

#include <errno.h>
#include <stdlib.h>

/* a value that does not fit is asked again in twice the room */
enum { KVAR_FIRST = 256, KVAR_LAST = 1 << 20 };

int
kvar_get(const char *name, char **value)
{
  size_t size = KVAR_FIRST;
  char  *buf  = NULL;

  for (;;) {
    buf = erealloc(buf, size);
    if (kvar_read(name, buf, size) >= 0) {
      *value = buf;
      return 0;
    }
    if (errno != ERANGE || size >= KVAR_LAST) {
      free(buf);
      return -1;
    }
    size *= 2;
  }
}

int
kvar_set(const char *name, const char *value)
{
  return kvar_write(name, value);
}
