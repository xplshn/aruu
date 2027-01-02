/* x86intrin.h: the vectors, and the instructions of the processor beside them */
#ifndef _X86INTRIN_H
#define _X86INTRIN_H

#include <immintrin.h>

__intrin unsigned long long
__rdtsc(void)
{
  unsigned __lo, __hi;
  __asm__ __volatile__("rdtsc" : "=a"(__lo), "=d"(__hi));
  return (unsigned long long)__hi << 32 | __lo;
}
__intrin unsigned long long
__rdtscp(unsigned *__cpu)
{
  unsigned __lo, __hi;
  __asm__ __volatile__("rdtscp" : "=a"(__lo), "=d"(__hi), "=c"(*__cpu));
  return (unsigned long long)__hi << 32 | __lo;
}
__intrin int
__bsfd(int __v)
{
  return __builtin_ctz(__v);
}
__intrin int
__bsrd(int __v)
{
  return 31 - __builtin_clz(__v);
}
__intrin int
__popcntd(unsigned __v)
{
  return __builtin_popcount(__v);
}
#define _popcnt32(v) __popcntd(v)
__intrin int
_bswap(int __v)
{
  return __builtin_bswap32(__v);
}
__intrin unsigned
__rold(unsigned __v, int __n)
{
  return __v << (__n & 31) | __v >> (-__n & 31);
}
__intrin unsigned
__rord(unsigned __v, int __n)
{
  return __v >> (__n & 31) | __v << (-__n & 31);
}
#define _rotl(v, n) __rold((v), (n))
#define _rotr(v, n) __rord((v), (n))
#ifdef __x86_64__
__intrin int
__bsfq(long long __v)
{
  return __builtin_ctzll(__v);
}
__intrin int
__bsrq(long long __v)
{
  return 63 - __builtin_clzll(__v);
}
__intrin long long
__popcntq(unsigned long long __v)
{
  return __builtin_popcountll(__v);
}
#define _popcnt64(v) __popcntq(v)
__intrin long long
_bswap64(long long __v)
{
  return __builtin_bswap64(__v);
}
__intrin unsigned long long
__rolq(unsigned long long __v, int __n)
{
  return __v << (__n & 63) | __v >> (-__n & 63);
}
__intrin unsigned long long
__rorq(unsigned long long __v, int __n)
{
  return __v >> (__n & 63) | __v << (-__n & 63);
}
#endif

#endif
