/* what the programs of the 128 bit type need of a libc, compiled by clang: there is none of the
 * target */
typedef __SIZE_TYPE__ size_t;

void *
memcpy(void *d, const void *s, size_t n)
{
  unsigned char       *x = d;
  const unsigned char *y = s;

  while (n--)
    *x++ = *y++;
  return d;
}

void *
memmove(void *d, const void *s, size_t n)
{
  unsigned char       *x = d;
  const unsigned char *y = s;

  if (x < y)
    return memcpy(d, s, n);
  while (n--)
    x[n] = y[n];
  return d;
}

void *
memset(void *d, int c, size_t n)
{
  unsigned char *x = d;

  while (n--)
    *x++ = c;
  return d;
}

/* of finite numbers, which is all that the tests divide by */
#define FAMILY(T, s)                                                                               \
  T fabs##s(T x)                                                                                   \
  {                                                                                                \
    return __builtin_fabs##s(x);                                                                   \
  }                                                                                                \
  T copysign##s(T x, T y)                                                                          \
  {                                                                                                \
    return __builtin_copysign##s(x, y);                                                            \
  }                                                                                                \
  T fmax##s(T a, T b)                                                                              \
  {                                                                                                \
    return a < b ? b : a;                                                                          \
  }                                                                                                \
  T logb##s(T x)                                                                                   \
  {                                                                                                \
    T e = 0;                                                                                       \
                                                                                                   \
    x = __builtin_fabs##s(x);                                                                      \
    if (x == 0)                                                                                    \
      return -(T)__builtin_inff();                                                                 \
    for (; x >= 2 && x * (T)0 == 0; x /= 2)                                                        \
      e++;                                                                                         \
    for (; x < 1; x *= 2)                                                                          \
      e--;                                                                                         \
    return x * (T)0 == 0 ? e : x;                                                                  \
  }                                                                                                \
  T scalbn##s(T x, int n)                                                                          \
  {                                                                                                \
    for (; n > 0; n--)                                                                             \
      x *= 2;                                                                                      \
    for (; n < 0; n++)                                                                             \
      x /= 2;                                                                                      \
    return x;                                                                                      \
  }
FAMILY(float, f)
FAMILY(double, )
FAMILY(long double, l)
