/* the system calls of the tests on this machine */

enum { SYS_WRITE = 4, SYS_EXIT = 1 };

static long
sys3(long n, long a, long b, long c)
{
  register long r7 __asm__("r7") = n, r __asm__("r0") = a, r1 __asm__("r1") = b,
                   r2 __asm__("r2") = c;

  __asm__ volatile("svc 0" : "+r"(r) : "r"(r7), "r"(r1), "r"(r2) : "memory");
  return r;
}
