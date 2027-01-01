/* see LICENSE file for copyright and license details */
#include <sys/ioctl.h>

#include "../util.h"

/* the columns of the terminal on fd, or 0 when it is not one or does not say */
int
termcolumns(int fd)
{
  struct winsize ws;

  return ioctl(fd, TIOCGWINSZ, &ws) == 0 ? ws.ws_col : 0;
}

/* the rows of the terminal on fd, or 0 when it is not one or does not say */
int
termrows(int fd)
{
  struct winsize ws;

  return ioctl(fd, TIOCGWINSZ, &ws) == 0 ? ws.ws_row : 0;
}
