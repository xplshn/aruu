/* tfround_arm64.c: the rounding mode is bits 22 and 23 of fpcr, which has up before down */
#include <stdint.h>
#include "quad.h"
#include "tfround.h"

int
__quad_rounding(void)
{
  static const int mode[] = {QUADNEAREST, QUADUP, QUADDOWN, QUADZERO};
  uint64_t         fpcr;

  __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
  return mode[fpcr >> 22 & 3];
}
