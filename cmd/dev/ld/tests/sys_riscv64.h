/* the system calls of the tests on this machine, and its thread pointer */

enum { SYS_WRITE = 64, SYS_EXIT = 93 };
/* the loader keeps its pointer to a block some way into it */
enum { TCB = 0, DTV_BIAS = 0x800 };

static long
sys3(long n, long a, long b, long c)
{
  register long a7 __asm__("a7") = n, r __asm__("a0") = a, a1 __asm__("a1") = b,
                   a2 __asm__("a2") = c;

  __asm__ volatile("ecall" : "+r"(r) : "r"(a7), "r"(a1), "r"(a2) : "memory");
  return r;
}

static inline void
set_thread_pointer(void *p)
{
  __asm__ volatile("mv tp, %0" ::"r"(p));
}
