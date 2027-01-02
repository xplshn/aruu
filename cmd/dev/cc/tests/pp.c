#include "t.h"
#define STR_(x)       #x
#define STR(x)        STR_(x)
#define CAT(a, b)     a##b
#define MAX(a, b)     ((a) > (b) ? (a) : (b))
#define FIRST(x, ...) x
#define CALL(f, ...)  f(__VA_ARGS__)
#define SIX           6
#if defined(SIX) && SIX * 7 == 42 && !defined(SEVEN)
#define ANSWER 42
#elif 1
#define ANSWER 0
#endif

#define OPT(a, ...)       a, ##__VA_ARGS__
#define NAMED(f, args...) f(args)
#define VAOPT(a, ...)     a __VA_OPT__(+) __VA_ARGS__
#define SVAOPT(...)       STR_(__VA_OPT__(yes)) "no"
#define EMPTY
/* what follows ", ##" is pasted as it was written, not expanded first */
#define JOIN_(x, a, b)  a##_##b
#define JOIN(args...)   JOIN_(0, ##args)
#define PAREN           (1)
#define PASTE3(a, b, c) a##b##c
#define NOTHING(x)      x##_
/* declared before the macro of the same name */
static int SELF = 4;
#define SELF    SELF + 1
#define F(x)    G x
#define G(x)    x + F
#define PRAG(x) _Pragma(#x)
#define HDR     <stddef.h>
#include HDR
#if !__has_include(<stddef.h>) || __has_include("no-such-header.h")
#error "__has_include"
#endif
#if - 1 < 0u
#error "unsigned comparison"
#endif
#if 'a' != 97 || '\xff' >= 0 || (1 ? 2 : 1 / 0) != 2 || (0 && 1 / 0)
#error "condition"
#endif
#ifndef __STDC_VERSION__
#error "__STDC_VERSION__"
#elifdef __STDC__
#else
#error "__STDC__"
#endif

static int
count(int n, ...)
{
  return n;
}
static int
one(void)
{
  return 1;
}
static int
add(int a, int b)
{
  return a + b;
}

static int
same(const char *a, const char *b)
{
  while (*a && *a == *b)
    a++, b++;
  return *a == *b;
}

/* numbers that end in an e, which take a sign written against them into themselves */
#define HEXE 0x2E
#define HEXP 0x1P

int
main(void)
{
  int CAT(va, lue) = 3;

  CHECK(value == 3);
  CHECK(same(STR(SIX), "6"));
  CHECK(same(STR_(SIX), "SIX"));
  CHECK(same(STR(a + b), "a + b"));
  CHECK(MAX(MAX(1, 9), 4) == 9);
  CHECK(FIRST(5, 6, 7) == 5);
  CHECK(CALL(add, 2, 3) == 5);
  CHECK(ANSWER == 42);
  CHECK(__STDC__ == 1 && __LINE__ == __LINE__);
  CHECK(count(OPT(0)) == 0 && count(OPT(2, 1, 2)) == 2);
  {
    int name_PAREN = 5;

    CHECK(JOIN(name, PAREN) == 5);
  }
  CHECK(NAMED(add, 1, 2) == 3 && NAMED(one) == 1);
  CHECK(VAOPT(1) == 1 && VAOPT(1, 2) == 3);
  CHECK(same(SVAOPT(), "no") && same(SVAOPT(1), "yesno"));
  CHECK(PASTE3(1, 2, 3) == 123 && PASTE3(, 4, 5) == 45 && PASTE3(6, , 7) == 67);
  CHECK(PASTE3(8, , ) == 8 && PASTE3(, , 9) == 9);
  {
    int a_ = 2, _ = 7;

    CHECK(SELF == 5);
    CHECK(NOTHING(a) == 2 && NOTHING() == 7);
    PRAG(GCC diagnostic push)
    CHECK(sizeof(size_t) == sizeof(void *));
    (void)a_;
    (void)_;
  }
  CHECK(HEXE+1 == 47 && HEXE-1 == 45);
  CHECK(__COUNTER__ == 0 && __COUNTER__ == 1);
  CHECK(same(STR(F(F(1))), "G G 1") && same(STR(F(1)(2)), "G 1(2)"));
  CHECK(same(STR(__LINE__ EMPTY), STR(__LINE__)));
  return 0;
}
