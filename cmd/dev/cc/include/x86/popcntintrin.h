/* popcntintrin.h: the count of set bits */
#ifndef _POPCNTINTRIN_H
#define _POPCNTINTRIN_H

static __inline__ int __attribute__((__always_inline__, __unused__))
_mm_popcnt_u32(unsigned __v)
{
  return __builtin_popcount(__v);
}
#ifdef __x86_64__
static __inline__ long long __attribute__((__always_inline__, __unused__))
_mm_popcnt_u64(unsigned long long __v)
{
  return __builtin_popcountll(__v);
}
#endif

#endif
