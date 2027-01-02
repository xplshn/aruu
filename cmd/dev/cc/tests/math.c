/* the __builtin_ names of math.h, with constants a compiler folds or calls on */
#include "t.h"

int
main(void)
{
  CHECK(__builtin_roundeven(2.5) == 2.0 && __builtin_roundeven(3.5) == 4.0);
  CHECK(__builtin_roundevenf(-2.5f) == -2.0f);
  CHECK(__builtin_floor(2.5) == 2.0 && __builtin_floorf(-2.5f) == -3.0f);
  CHECK(__builtin_ceill(2.5L) == 3.0L && __builtin_fabsl(-1.5L) == 1.5L);
  CHECK(__builtin_ldexp(1.5, 3) == 12.0 && __builtin_rint(0.75) == 1.0);
  CHECK(__builtin_fmin(1.0, 2.0) == 1.0 && __builtin_fmaxf(1.0f, 2.0f) == 2.0f);
  CHECK(__builtin_lround(2.5) == 3 && __builtin_llround(4.0) == 4);
  CHECK(__builtin_sqrt(16.0) == 4.0 && __builtin_pow(2.0, 10.0) == 1024.0);
  CHECK(__builtin_copysignf(2.0f, -1.0f) == -2.0f);
  CHECK(sizeof __builtin_sinf(0.0f) == sizeof(float));
  CHECK(sizeof __builtin_logl(1.0L) == sizeof(long double));
  volatile double      n = __builtin_nan(""), m = -0.0, one = 1.0, two = 2.0;
  volatile float       f = -1.0f;
  volatile long double l = -1.0L, p = 1.0L;
  CHECK(
      __builtin_signbit(m) && !__builtin_signbit(one) && __builtin_signbitf(f)
      && __builtin_signbitl(l)
  );
  CHECK(!__builtin_signbit(p) && __builtin_isunordered(n, one) && !__builtin_isunordered(one, two));
  CHECK(
      __builtin_isgreater(two, one) && !__builtin_isgreater(n, one) && __builtin_isless(one, two)
  );
  CHECK(
      __builtin_isgreaterequal(one, one) && __builtin_islessequal(one, two)
      && !__builtin_islessgreater(n, n)
  );
  CHECK(__builtin_islessgreater(one, two) && !__builtin_islessgreater(one, one));
  return 0;
}
