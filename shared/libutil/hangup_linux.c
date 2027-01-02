/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

/* vhangup is a linux interface: pmusl declares it only under this gate, which the file asks for
 * before its includes */
#define _KERNEL_INTERFACES 1
#include "../source.h"
#include "../util.h"

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

/* vhangup hangs up the controlling terminal, so the line is taken first */
int
ttyhangup(const char *tty)
{
  int fd, err, ret = 0;

  if ((fd = open(tty, O_RDWR)) < 0)
    return -1;
  if (takectty(fd, 1) != 0 || vhangup() != 0)
    ret = -1;
  err = errno;
  close(fd);
  errno = err;
  return ret;
}
