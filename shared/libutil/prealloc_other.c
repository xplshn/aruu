/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../filesystem.h"

#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

/* a system with no call to reserve space has it written: each block is read and put back (zeros
 * past the end), so the disk holds it and what was there stays. not atomic, which the call it
 * stands for is */
int
prealloc(int fd, off_t off, off_t len)
{
  char    buf[4096];
  off_t   at, end = off + len;
  ssize_t n;

  if (off < 0 || len <= 0)
    return EINVAL;
  for (at = off; at < end; at += n) {
    size_t want = end - at < (off_t)sizeof(buf) ? (size_t)(end - at) : sizeof(buf);

    n = pread(fd, buf, want, at);
    if (n < 0)
      return errno;
    if (n == 0) {
      /* past the end: zeros */
      for (n = 0; n < (ssize_t)want; n++)
        buf[n] = 0;
    }
    if (pwrite(fd, buf, n, at) != n)
      return errno ? errno : EIO;
  }
  return 0;
}
