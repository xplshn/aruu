/* the two calls a programme without a libc needs, for each machine */

static long
sys3(long n, long a, long b, long c)
{
#if defined(__x86_64__)
  long r;

  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
#elif defined(__i386__)
  long r;

  __asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b), "d"(c) : "memory");
#elif defined(__aarch64__)
  register long x8 __asm__("x8") = n, r __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c;

  __asm__ volatile("svc 0" : "+r"(r) : "r"(x8), "r"(x1), "r"(x2) : "memory");
#elif defined(__riscv)
  register long a7 __asm__("a7") = n, r __asm__("a0") = a, a1 __asm__("a1") = b, a2 __asm__("a2") = c;

  __asm__ volatile("ecall" : "+r"(r) : "r"(a7), "r"(a1), "r"(a2) : "memory");
#elif defined(__arm__)
  register long r7 __asm__("r7") = n, r __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c;

  __asm__ volatile("svc 0" : "+r"(r) : "r"(r7), "r"(r1), "r"(r2) : "memory");
#endif
  return r;
}

#if defined(__x86_64__)
#define SYS_WRITE 1
#define SYS_EXIT  60
#elif defined(__i386__) || defined(__arm__)
#define SYS_WRITE 4
#define SYS_EXIT  1
#else
#define SYS_WRITE 64
#define SYS_EXIT  93
#endif

static void
print(const char *s)
{
  long n = 0;

  while (s[n])
    ++n;
  sys3(SYS_WRITE, 1, (long)s, n);
}

static void
print_number(const char *what, long v)
{
  char  b[24];
  char *p = b + sizeof(b);

  *--p = '\0';
  *--p = '\n';
  do
    *--p = '0' + v % 10;
  while (v /= 10);
  print(what);
  print(p);
}
