/* see LICENSE file for copyright and license details */
/* the kernel says all of this in its variables */
#include "../source.h"
#include "../sysinfo.h"

#include <sys/param.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <vm/vm_param.h>

#include <errno.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* a counter, of the width the kernel gives it */
static int
number(const char *name, unsigned long long *value)
{
  union {
    uint32_t u32;
    uint64_t u64;
  } v;
  size_t len = sizeof(v);

  if (sysctlbyname(name, &v, &len, NULL, 0) < 0)
    return -1;
  *value = len == sizeof(v.u32) ? v.u32 : v.u64;
  return 0;
}

int
get_uptime(long *uptime_secs)
{
  struct timeval  boot;
  struct timespec now;
  size_t          len = sizeof(boot);

  if (sysctlbyname("kern.boottime", &boot, &len, NULL, 0) < 0
      || clock_gettime(CLOCK_REALTIME, &now) < 0)
    return -1;
  *uptime_secs = now.tv_sec - boot.tv_sec;
  return 0;
}

/* each swap device is a record of its own, asked by its number until there is none */
static int
swap(struct MemInfo *mi, unsigned long long page)
{
  struct xswdev xsw;
  int           mib[CTL_MAXNAME];
  size_t        n = CTL_MAXNAME, len;

  if (sysctlnametomib("vm.swap_info", mib, &n) < 0)
    return -1;
  for (mib[n] = 0;; mib[n]++) {
    len = sizeof(xsw);
    if (sysctl(mib, n + 1, &xsw, &len, NULL, 0) < 0)
      return errno == ENOENT ? 0 : -1;
    mi->totalswap += (unsigned long long)xsw.xsw_nblks * page;
    mi->freeswap += (unsigned long long)(xsw.xsw_nblks - xsw.xsw_used) * page;
  }
}

int
get_meminfo(struct MemInfo *mi)
{
  unsigned long long page, unused, inactive, laundry;

  memset(mi, 0, sizeof(*mi));
  page = sysconf(_SC_PAGESIZE);
  if (number("hw.physmem", &mi->total) < 0 || number("vm.stats.vm.v_free_count", &unused) < 0
      || number("vm.stats.vm.v_inactive_count", &inactive) < 0
      || number("vm.stats.vm.v_laundry_count", &laundry) < 0
      || number("vfs.bufspace", &mi->buffers) < 0)
    return -1;
  mi->free      = unused * page;
  mi->cached    = inactive * page;
  mi->available = (unused + inactive + laundry) * page;
  return swap(mi, page);
}

ssize_t
get_dmesg(char *buf, size_t len)
{
  if (sysctlbyname("kern.msgbuf", buf, &len, NULL, 0) < 0 && !(buf && errno == ENOMEM))
    return -1;
  /* the text ends with its nul, which is not of it */
  if (buf && len && !buf[len - 1])
    len--;
  return len;
}

int
clear_dmesg(void)
{
  int one = 1;

  return sysctlbyname("kern.msgbuf_clear", NULL, NULL, &one, sizeof(one));
}

/* the console of this kernel takes every message or none: it has no level */
int
set_console_level(int level)
{
  (void)level;
  errno = EINVAL;
  return -1;
}
