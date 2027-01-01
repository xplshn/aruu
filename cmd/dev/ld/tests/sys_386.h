/* the system calls of the tests on this machine */

enum { SYS_WRITE = 4, SYS_EXIT = 1 };

static long
sys3(long n, long a, long b, long c)
{
  long r;

  __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b), "d"(c) : "memory");
  return r;
}
