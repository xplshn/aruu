/* int128_other.c: the 128 bit product and division of a machine with no assembly of its own for them. neither is written
 * with the operator it implements, which a compiler turns into the call */
#include <stdint.h>

typedef unsigned __int128 u128;

u128 __multi3(u128 a, u128 b);
u128 __udivmodti4(u128 n, u128 d, u128 *rem);

u128
__multi3(u128 a, u128 b)
{
  uint64_t al = (uint64_t)a, bl = (uint64_t)b, ah = (uint64_t)(a >> 64), bh = (uint64_t)(b >> 64);
  uint64_t a0 = al & 0xffffffffu, a1 = al >> 32, b0 = bl & 0xffffffffu, b1 = bl >> 32;
  uint64_t low = a0 * b0, mid = a1 * b0 + (low >> 32), mid2 = a0 * b1 + (mid & 0xffffffffu);
  uint64_t high = a1 * b1 + (mid >> 32) + (mid2 >> 32) + al * bh + ah * bl;

  return (u128)high << 64 | (mid2 << 32 | (low & 0xffffffffu));
}

/* a bit of the quotient at a time. a divisor of zero gives a quotient of all ones */
u128
__udivmodti4(u128 n, u128 d, u128 *rem)
{
  u128 q = 0, r = 0;
  int  i;

  for (i = 127; i >= 0; i--) {
    r = r << 1 | ((n >> i) & 1);
    if (r >= d) {
      r -= d;
      q |= (u128)1 << i;
    }
  }
  if (rem)
    *rem = r;
  return q;
}
