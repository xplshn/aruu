#ifndef _CC_LIMITS_H
#define _CC_LIMITS_H

/* the header of the libc is told not to come back for this one */
#define _GCC_LIMITS_H_

#if __has_include_next(<limits.h>)
#include_next <limits.h>
#endif

/* what the compiler knows is said over what the libc said */
#undef CHAR_BIT
#undef CHAR_MIN
#undef CHAR_MAX
#undef SCHAR_MIN
#undef SCHAR_MAX
#undef UCHAR_MAX
#undef SHRT_MIN
#undef SHRT_MAX
#undef USHRT_MAX
#undef INT_MIN
#undef INT_MAX
#undef UINT_MAX
#undef LONG_MIN
#undef LONG_MAX
#undef ULONG_MAX
#undef LLONG_MIN
#undef LLONG_MAX
#undef ULLONG_MAX

#define CHAR_BIT  __CHAR_BIT__
#define SCHAR_MAX __SCHAR_MAX__
#define SCHAR_MIN (-SCHAR_MAX - 1)
#define UCHAR_MAX (SCHAR_MAX * 2 + 1)
#ifdef __CHAR_UNSIGNED__
#define CHAR_MIN 0
#define CHAR_MAX UCHAR_MAX
#else
#define CHAR_MIN SCHAR_MIN
#define CHAR_MAX SCHAR_MAX
#endif
#define SHRT_MAX   __SHRT_MAX__
#define SHRT_MIN   (-SHRT_MAX - 1)
#define USHRT_MAX  (SHRT_MAX * 2 + 1)
#define INT_MAX    __INT_MAX__
#define INT_MIN    (-INT_MAX - 1)
#define UINT_MAX   (INT_MAX * 2U + 1U)
#define LONG_MAX   __LONG_MAX__
#define LONG_MIN   (-LONG_MAX - 1L)
#define ULONG_MAX  (LONG_MAX * 2UL + 1UL)
#define LLONG_MAX  __LONG_LONG_MAX__
#define LLONG_MIN  (-LLONG_MAX - 1LL)
#define ULLONG_MAX (LLONG_MAX * 2ULL + 1ULL)

#ifndef MB_LEN_MAX
#define MB_LEN_MAX 1
#endif

#define BOOL_WIDTH      1
#define CHAR_WIDTH      CHAR_BIT
#define SCHAR_WIDTH     CHAR_BIT
#define UCHAR_WIDTH     CHAR_BIT
#define SHRT_WIDTH      (__SIZEOF_SHORT__ * CHAR_BIT)
#define USHRT_WIDTH     SHRT_WIDTH
#define INT_WIDTH       (__SIZEOF_INT__ * CHAR_BIT)
#define UINT_WIDTH      INT_WIDTH
#define LONG_WIDTH      (__SIZEOF_LONG__ * CHAR_BIT)
#define ULONG_WIDTH     LONG_WIDTH
#define LLONG_WIDTH     (__SIZEOF_LONG_LONG__ * CHAR_BIT)
#define ULLONG_WIDTH    LLONG_WIDTH
#define BITINT_MAXWIDTH __BITINT_MAXWIDTH__

#endif
