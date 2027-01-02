/* tfround_riscv64.c: the rounding mode is frm. ties away from zero, which quad.h has not, round to
 * even */
#include "quad.h"
#include "tfround.h"

int
__quad_rounding(void)
{
  static const int mode[8] = {QUADNEAREST, QUADZERO, QUADDOWN, QUADUP, QUADNEAREST};
  unsigned long    frm;

  __asm__ __volatile__("frrm %0" : "=r"(frm));
  return mode[frm & 7];
}
