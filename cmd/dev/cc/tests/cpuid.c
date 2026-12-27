/* <cpuid.h>: the maker is told by leaf 0, and a leaf past the last one gives 0 */
#include "t.h"
#ifdef __x86_64__
#include <cpuid.h>
#endif

int
main(void)
{
#ifdef __x86_64__
  unsigned a, b = 0, c, d, sig = 0, max = __get_cpuid_max(0, &sig);

  CHECK(max >= 1 && __get_cpuid(0, &a, &b, &c, &d) && a == max && b == sig);
  CHECK(__get_cpuid(1, &a, &b, &c, &d) && (d & bit_SSE2));
  CHECK(!__get_cpuid(max + 1, &a, &b, &c, &d));
  CHECK(__get_cpuid_max(0x80000000u, 0) >= 0x80000001u);
#endif
  return 0;
}
