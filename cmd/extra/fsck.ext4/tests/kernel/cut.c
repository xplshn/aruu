/* LD_PRELOAD for fsck.ext4: the process ends at the write after the CUT_AFTER-th, as a power cut
 * would, and says to CUT_COUNT how many writes a whole run makes */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static long written;

static __attribute__((destructor)) void
report(void)
{
  const char *f = getenv("CUT_COUNT");
  FILE       *o = f ? fopen(f, "w") : NULL;

  if (o) {
    fprintf(o, "%ld\n", written);
    fclose(o);
  }
}

ssize_t
pwrite(int fd, const void *buf, size_t n, off_t at)
{
  static ssize_t (*real)(int, const void *, size_t, off_t);
  const char *after = getenv("CUT_AFTER");

  if (!real)
    real = (ssize_t(*)(int, const void *, size_t, off_t))dlsym(RTLD_NEXT, "pwrite");
  if (after && written >= atol(after))
    _exit(99);
  written++;
  return real(fd, buf, n, at);
}

ssize_t
pwrite64(int fd, const void *buf, size_t n, off_t at)
{
  return pwrite(fd, buf, n, at);
}
