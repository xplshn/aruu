/* what a static link has to get right without the help of a libc */

#include "sys.h"

extern int         lib_add(int, int);
extern int         lib_table[4];
extern int         lib_common;
extern int         missing __attribute__((weak));
extern const char *lib_name(void);
extern void (*__init_array_start[])(void);
extern void (*__init_array_end[])(void);
extern const int __start_myset[], __stop_myset[];

int        common_value;
static int order;

static int
twice(int v)
{
  return 2 * v;
}

static int
thrice(int v)
{
  return 3 * v;
}

int (*const ops[])(int)          = {twice, thrice};
static const char *const words[] = {"alpha", "beta", "alpha"};
static int              *pointer = &lib_table[2];

__attribute__((section("myset"), used)) static const int set_a = 5;
__attribute__((section("myset"), used)) static const int set_b = 7;

__attribute__((constructor(102))) static void
second(void)
{
  order = order * 10 + 2;
}

__attribute__((constructor(101))) static void
first(void)
{
  order = order * 10 + 1;
}

__attribute__((constructor)) static void
last(void)
{
  order = order * 10 + 3;
}

static int
start(void)
{
  long sum = 0;

  for (void (**f)(void) = __init_array_start; f < __init_array_end; ++f)
    (*f)();
  print_number("order ", order);
  print_number("ops ", ops[0](10) + ops[1](100));
  print_number("add ", lib_add(2, 3));
  print_number("table ", *pointer + lib_table[3]);
  common_value = 40;
  lib_common += common_value + 2;
  print_number("common ", lib_common);
  print_number("missing ", &missing != 0);
  for (int i = 0; i < 3; ++i) {
    print(words[i]);
    print(" ");
  }
  print(lib_name());
  print("\n");
  for (const int *p = __start_myset; p < __stop_myset; ++p)
    sum += *p;
  print_number("set ", sum);
  return 0;
}

void
_start(void)
{
  int r = start();

  sys3(SYS_EXIT, r, 0, 0);
  __builtin_unreachable();
}
