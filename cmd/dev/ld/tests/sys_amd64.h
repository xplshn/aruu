/* the system calls of the tests on this machine */

enum { SYS_WRITE = 1, SYS_EXIT = 60 };

static long
sys3(long n, long a, long b, long c)
{
  long r;

  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
  return r;
}
