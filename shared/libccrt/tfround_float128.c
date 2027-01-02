/* tfround_float128.c: where __float128 is, the rounding mode is that of the sse unit, whose order
 * quad.h has */
#include "tfround.h"

int
__quad_rounding(void)
{
  unsigned csr;

  __asm__ __volatile__("stmxcsr %0" : "=m"(csr));
  return csr >> 13 & 3;
}
