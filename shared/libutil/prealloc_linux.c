/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../filesystem.h"

#include <fcntl.h>

/* the kernel allocates it in one call */
int
prealloc(int fd, off_t off, off_t len)
{
  return posix_fallocate(fd, off, len);
}
