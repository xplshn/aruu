/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../aruu_paths.h"
#include "../util.h"

#include <fcntl.h>
#include <unistd.h>

/* n random bytes, at most what one getentropy gives. the device is read where
 * the system call is missing from the kernel that runs */
int
fill_random(void *buf, size_t n)
{
  int    fd;
  size_t off;

  if (getentropy(buf, n) == 0)
    return 0;
  if ((fd = open(ARUU_PATH_DEVURANDOM, O_RDONLY)) < 0) {
    weprintf("open %s:", ARUU_PATH_DEVURANDOM);
    return -1;
  }
  for (off = 0; off < n;) {
    ssize_t r = read(fd, (char *)buf + off, n - off);
    if (r <= 0) {
      close(fd);
      weprintf("read %s:", ARUU_PATH_DEVURANDOM);
      return -1;
    }
    off += (size_t)r;
  }
  close(fd);
  return 0;
}
