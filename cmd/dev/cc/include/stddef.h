#ifndef _STDDEF_H
#define _STDDEF_H

typedef __SIZE_TYPE__    size_t;
typedef __WCHAR_TYPE__   wchar_t;
typedef __PTRDIFF_TYPE__ ptrdiff_t;

#if __STDC_VERSION__ >= 202311L
typedef typeof(nullptr) nullptr_t;
#undef unreachable
#define unreachable() __builtin_unreachable()
#endif

#if __STDC_VERSION__ >= 201112L
typedef union {
  long long   __ll;
  long double __ld;
} max_align_t;
#endif

#ifndef NULL
#define NULL ((void *)0)
#endif

#undef offsetof
#define offsetof(type, field) __builtin_offsetof(type, field)

#endif

/* some older libcs require a wint_t from <stddef.h> (when requested
 * by __need_wint_t, as otherwise stddef.h isnt allowed to
 * define this type). note that this must be outside the normal
 * _STDDEF_H guard, so that it works even when we've included the file
 * already (without requiring wint_t). some other libs define _WINT_T
 * if they've already provided that type, so we can use that as guard
 * TCC defines __WINT_TYPE__ for us */
#if defined(__need_wint_t)
#ifndef _WINT_T
#define _WINT_T
typedef __WINT_TYPE__ wint_t;
#endif
#undef __need_wint_t
#endif
