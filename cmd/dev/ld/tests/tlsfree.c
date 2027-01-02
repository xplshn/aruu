/* the dynamic sequences of thread locals in a program without a libc, which
 * sets up its own thread pointer */

#include "sys.h"

extern __thread int other, zeroed_other;
static __thread int own = 10;

/* the image of the thread locals, which the program headers name */
struct Segment {
  unsigned      type, flags;
  unsigned long offset, vma, lma, filesz, memsz, align;
};
extern const char __ehdr_start[] __attribute__((visibility("hidden")));

enum { PT_TLS_ = 7, PHOFF = 32, PHNUM = 56 };

static _Alignas(16) char block[256];

/* what a machine that asks for a thread local by a pair calls */
void *
__tls_get_addr(const unsigned long *pair)
{
  return pair[0] == 1 ? block + TCB + DTV_BIAS + pair[1] : 0;
}

__attribute__((noinline)) static int
sum(void)
{
  zeroed_other += 3;
  return ++other + own++ + zeroed_other;
}

void
_start(void)
{
  const struct Segment *s = (const void *)(__ehdr_start + *(const unsigned long *)(__ehdr_start + PHOFF));
  unsigned              n = *(const unsigned short *)(__ehdr_start + PHNUM);

  for (unsigned i = 0; i < n; ++i)
    if (s[i].type == PT_TLS_)
      for (unsigned long k = 0; k < s[i].filesz; ++k)
        block[TCB + k] = ((const char *)s[i].vma)[k];
  set_thread_pointer(block);
  print_number("tls ", sum());
  sys3(SYS_EXIT, 0, 0, 0);
}
