/* what the toolchain asks of a string that libc does not say */

#ifndef ARUU_DEV_STRS_H
#define ARUU_DEV_STRS_H

#include <string.h>

static inline int
hasprefix(const char *s, const char *prefix)
{
  return strncmp(s, prefix, strlen(prefix)) == 0;
}

#endif /* ARUU_DEV_STRS_H */
