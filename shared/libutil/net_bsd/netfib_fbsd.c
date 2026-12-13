/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <sys/socket.h>

int
net_bsd_fib_mib(int fib, int mib[7])
{
  mib[5] = fib;
  return 0;
}

int
net_bsd_fib_socket(int s, int fib)
{
  return setsockopt(s, SOL_SOCKET, SO_SETFIB, &fib, sizeof fib);
}
