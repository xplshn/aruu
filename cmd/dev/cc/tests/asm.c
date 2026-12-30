/* inline assembly of the extensions, on the one target that takes it */
#include "t.h"

#ifdef __x86_64__

static inline long
syscall3(long n, long a, long b, long c)
{
  long ret;

  __asm__ __volatile__("syscall"
                       : "=a"(ret)
                       : "a"(n), "D"(a), "S"(b), "d"(c)
                       : "rcx", "r11", "memory");
  return ret;
}

/* the form musl has for the arguments that have no letter */
static inline long
syscall6(long n, long a, long b, long c, long d, long e, long g)
{
  unsigned long ret;
  register long r10 __asm__("r10") = d;
  register long r8 __asm__("r8")   = e;
  register long r9 __asm__("r9")   = g;

  __asm__ __volatile__("syscall"
                       : "=a"(ret)
                       : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
                       : "rcx", "r11", "memory");
  return ret;
}

register unsigned long stack __asm__("rsp");

/* a register variable read, written and named once more, as a kernel switches
 * stacks with */
static long
named_twice(long v)
{
  register long r11 __asm__("r11") = v;

  __asm__("addq %1, %0" : "+r"(r11) : "r"(r11));
  return r11;
}

static int table[4] = {10, 20, 30, 40};
__asm__(".data\n"
        ".globl asm_word\n"
        "asm_word:\n"
        "\t.long 1234\n"
        ".text\n");
extern int asm_word;

struct bits {
  unsigned low : 4, high : 4;
};

static int
parse(int x)
{
  __asm__ goto("cmpl $0, %0\n\t"
               "je %l[zero]\n\t"
               "jl %l1"
               :
               : "r"(x)
               : "cc"
               : negative, zero);
  return 1;
negative:
  return 2;
zero:
  return 3;
}

static int
counted(int x)
{
  /* an operand read and written counts twice before the labels */
  __asm__ goto("addl $1, %0\n\tjz %l2" : "+r"(x) : : "cc" : wrapped);
  return x;
wrapped:
  return -1;
}

static int counter;
int                     shared_counter;
static struct {
  int a, b[4];
} grouped;

/* memory which is named in the template needs no address in a register */
static int
at_symbols(void)
{
  int r;

  __asm__("incl %0" : "+m"(counter));
  __asm__("addl $5, %0" : "+m"(grouped.b[2]));
  __asm__("movl $7, %0" : "=m"(shared_counter));
  __asm__("movl %1, %0\n\taddl %2, %0" : "=&r"(r) : "m"(shared_counter), "m"(grouped.b[2]));
  return r + counter;
}

int
main(void)
{
  unsigned long u = 0x12345678;
  unsigned      lo, hi;
  int           a = 3, b = 4, r, i, sum = 0;
  long          l;
  char          c;
  _Bool         below;
  struct bits   bits = {0};
  double        d    = 2.5, e;

  CHECK(syscall3(1, 1, (long)"", 0) == 0);
  CHECK(syscall6(9, 0, 4096, 3, 0x22, -1, 0) > 0);

  __asm__("addl %1, %0" : "+r"(a) : "r"(b) : "cc");
  CHECK(a == 7);
  __asm__("imull %[two], %[sum]" : [sum] "+&r"(a) : [two] "rm"(b));
  CHECK(a == 28);
  __asm__("leal (%1,%2), %0" : "=r"(r) : "0"(a), "r"(b));
  CHECK(r == a + b || r == 32);
  __asm__("movl %1, %0" : "=m"(r) : "ri"(77));
  CHECK(r == 77);
  __asm__("incl %0" : "+m"(table[2]));
  CHECK(table[2] == 31);
  __asm__("movl %1, %0" : "=r"(r) : "m"(table[3]));
  CHECK(r == 40);
  __asm__("movq $%c1, %0" : "=r"(l) : "i"(sizeof(table) + 1));
  CHECK(l == 17);
  __asm__("movl (%c1), %0" : "=r"(r) : "i"(&table[1]));
  CHECK(r == 20);
  __asm__("cmpl %2, %1" : "=@ccb"(below) : "r"(1), "r"(2));
  CHECK(below);
  __asm__("cmpq %2, %1" : "=@ccz"(l) : "r"(u), "r"(u));
  CHECK(l == 1);
  __asm__("rdtsc" : "=a"(lo), "=d"(hi));
  CHECK(lo || hi);
  c = 'a';
  __asm__("incb %b0" : "+q"(c));
  CHECK(c == 'b');
  __asm__("movzbl %h1, %0" : "=r"(r) : "a"(0x4200));
  CHECK(r == 0x42);
  __asm__("bswapl %k0" : "=r"(r) : "0"(0x01020304));
  CHECK(r == 0x04030201);
  __asm__("movl $9, %0" : "=r"(a));
  bits.high = 3;
  __asm__("movl $5, %0" : "=r"(r));
  CHECK(a == 9 && r == 5 && bits.high == 3);
  __asm__("movq %1, %0" : "=r"(e) : "r"(d));
  CHECK(e == 2.5);
  __asm__("{movl $1, %0|bad}" : "=r"(r));
  CHECK(r == 1);
  __asm__("nop # {%%eax}");
  __asm__ __volatile__("" ::: "memory");
  __asm__("movq %%rsp, %0" : "=r"(l), "+r"(stack));
  CHECK((l & 7) == 0);
  CHECK(asm_word == 1234);
  CHECK(named_twice(21) == 42);
  CHECK(at_symbols() == 13 && counter == 1 && shared_counter == 7);
  CHECK(parse(5) == 1 && parse(-5) == 2 && parse(0) == 3);
  CHECK(counted(1) == 2 && counted(-1) == -1);
  for (i = 0; i < 1000000; i++)
    __asm__("addl %1, %0" : "+r"(sum) : "r"(1));
  CHECK(sum == 1000000);
  return 0;
}

#elif defined __i386__

static unsigned long long
product(unsigned a, unsigned b)
{
  unsigned long long wide;

  /* "A" is a value of 64 bits in edx and eax */
  __asm__("mull %2" : "=A"(wide) : "a"(a), "rm"(b));
  return wide;
}

int
main(void)
{
  unsigned long long wide = 0xffffffffull;
  unsigned           low, high;

  CHECK(product(0x10000u, 0x30000u) == 0x300000000ull);
  __asm__("addl $1, %%eax; adcl $0, %%edx" : "=A"(wide) : "0"(wide));
  CHECK(wide == 0x100000000ull);
  __asm__("movl %%eax, %0; movl %%edx, %1" : "=&rm"(low), "=&rm"(high) : "A"(0x200000001ull));
  CHECK(low == 1 && high == 2);
  /* two words that may be in memory stay there */
  __asm__("" : "+rm"(wide));
  __asm__("addl $1, %0" : "+rm"(low) : "g"(wide));
  CHECK(wide == 0x100000000ull && low == 2);
  return 0;
}

#else

int
main(void)
{
  return 0;
}

#endif
