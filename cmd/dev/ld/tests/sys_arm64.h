/* the system calls of the tests on this machine, and its thread pointer */

enum { SYS_WRITE = 64, SYS_EXIT = 93 };
/* the block follows two words for the thread */
enum { TCB = 16, DTV_BIAS = 0 };

static long
sys3(long n, long a, long b, long c)
{
  register long x8 __asm__("x8") = n, r __asm__("x0") = a, x1 __asm__("x1") = b,
                   x2 __asm__("x2") = c;

  __asm__ volatile("svc 0" : "+r"(r) : "r"(x8), "r"(x1), "r"(x2) : "memory");
  return r;
}

static inline void
set_thread_pointer(void *p)
{
  __asm__ volatile("msr tpidr_el0, %0" ::"r"(p));
}
