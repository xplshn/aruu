/* what complex.c needs of it. the functions are those of libc.c */
#define INFINITY    __builtin_inff()
#define isinf(x)    __builtin_isinf(x)
#define isnan(x)    __builtin_isnan(x)
#define isfinite(x) __builtin_isfinite(x)
#define FAMILY(T, s)                                                                               \
  T fabs##s(T);                                                                                    \
  T copysign##s(T, T);                                                                             \
  T fmax##s(T, T);                                                                                 \
  T logb##s(T);                                                                                    \
  T scalbn##s(T, int);
FAMILY(float, f)
FAMILY(double, )
FAMILY(long double, l)
#undef FAMILY
