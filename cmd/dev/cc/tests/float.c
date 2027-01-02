#include <float.h>
#include <math.h>
#include "t.h"

int
main(void)
{
  volatile double             d = 2.5, z = 0.0;
  volatile float              f = 0.1f;
  volatile long long          l = 1LL << 40;
  volatile unsigned long long u = 0xfffffffffffff000ULL;
  double                      nan;

  CHECK(d * 4 == 10.0);
  CHECK((int)d == 2 && (int)-d == -2);
  CHECK(f * 10 > 0.99f && f * 10 < 1.01f);
  CHECK((double)l == 1099511627776.0);
  CHECK((double)u > 1.8e19);
  CHECK((unsigned long long)(double)u == u);
  nan = z / z;
  CHECK(nan != nan);
  CHECK(!(nan < 1) && !(nan >= 1));
  CHECK(0x1p4 == 16.0);
  CHECK(1.0 / 3 < 0.34 && -d < d);
  CHECK(
      FLT_EVAL_METHOD == 0 && FLT_DECIMAL_DIG == 9 && DBL_DECIMAL_DIG == 17
      && LDBL_DECIMAL_DIG >= 17
  );
  CHECK(FLT_TRUE_MIN > 0 && FLT_TRUE_MIN < FLT_MIN && DBL_TRUE_MIN > 0 && DBL_TRUE_MIN < DBL_MIN);
  /* what math.h makes of it */
  CHECK(sizeof(float_t) == sizeof(float) && sizeof(double_t) == sizeof(double));
  CHECK(
      LDBL_TRUE_MIN > 0 && LDBL_TRUE_MIN < LDBL_MIN
      && FLT_HAS_SUBNORM + DBL_HAS_SUBNORM + LDBL_HAS_SUBNORM == 3
  );
  return 0;
}
