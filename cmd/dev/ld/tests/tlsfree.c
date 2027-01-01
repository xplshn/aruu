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

enum { PT_TLS_ = 7, PHOFF = 32, PHNUM = 56, DTV_BIAS = 0x800 };

static _Alignas(16) char block[256];

#if defined(__aarch64__)
enum { TCB = 16 }; /* the block follows two words for the thread */

static void
set_thread_pointer(void *p)
{
  __asm__ volatile("msr tpidr_el0, %0" ::"r"(p));
}
#elif defined(__riscv)
enum { TCB = 0 };

static void
set_thread_pointer(void *p)
{
  __asm__ volatile("mv tp, %0" ::"r"(p));
}

/* the loader keeps its pointer to a block some way into it */
void *
__tls_get_addr(const unsigned long *pair)
{
  return pair[0] == 1 ? block + TCB + DTV_BIAS + pair[1] : 0;
}
#endif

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
