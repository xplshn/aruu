/* the atomic accesses of every width that cc inlines, each as a function, so that the checks of
 * this directory call them from the other side of a call. compiled by cc for the target, and run
 * under the emulator of that target by atomic-run.sh. the names are the width last: ld is a plain
 * read, st a plain write, xchg an exchange, cas a compare and exchange, fadd, fsub, fand, for and
 * fxor the fetch operations, cadd the compound assignment */

#define OPS(T, N)                                                                                  \
  T ld##N(_Atomic T *p)                                                                            \
  {                                                                                                \
    return *p;                                                                                     \
  }                                                                                                \
  void st##N(_Atomic T *p, T v)                                                                    \
  {                                                                                                \
    *p = v;                                                                                        \
  }                                                                                                \
  T xchg##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    return __atomic_exchange_n(p, v, 5);                                                           \
  }                                                                                                \
  int cas##N(_Atomic T *p, T *e, T d)                                                              \
  {                                                                                                \
    return __atomic_compare_exchange_n(p, e, d, 0, 5, 5);                                          \
  }                                                                                                \
  T fadd##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    return __atomic_fetch_add(p, v, 5);                                                            \
  }                                                                                                \
  T fsub##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    return __atomic_fetch_sub(p, v, 5);                                                            \
  }                                                                                                \
  T fand##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    return __atomic_fetch_and(p, v, 5);                                                            \
  }                                                                                                \
  T for##N(_Atomic T *p, T v)                                                                      \
  {                                                                                                \
    return __atomic_fetch_or(p, v, 5);                                                             \
  }                                                                                                \
  T fxor##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    return __atomic_fetch_xor(p, v, 5);                                                            \
  }                                                                                                \
  T cadd##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    *p += v;                                                                                       \
    return *p;                                                                                     \
  }

/* a floating object, whose bits go through the integer instructions, and the compound operators no
 * instruction does, which loop */
#define REAL(T, N)                                                                                 \
  T ld##N(_Atomic T *p)                                                                            \
  {                                                                                                \
    return *p;                                                                                     \
  }                                                                                                \
  void st##N(_Atomic T *p, T v)                                                                    \
  {                                                                                                \
    *p = v;                                                                                        \
  }                                                                                                \
  T cadd##N(_Atomic T *p, T v)                                                                     \
  {                                                                                                \
    return *p += v;                                                                                \
  }                                                                                                \
  T inc##N(_Atomic T *p)                                                                           \
  {                                                                                                \
    return (*p)++;                                                                                 \
  }

REAL(float, f)
REAL(double, d)

int
cmul4(_Atomic int *p, int v)
{
  return *p *= v;
}

OPS(signed char, 1)
OPS(short, 2)
OPS(int, 4)
OPS(long, 8)

int *
ldp(_Atomic(int *) *p)
{
  return *p;
}
int *
addp(_Atomic(int *) *p, long n)
{
  *p += n;
  return *p;
}
