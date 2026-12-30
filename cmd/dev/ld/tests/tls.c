/* thread locals as -fPIC code reaches them, which a program turns into reads of
 * the thread pointer */
#include <stdio.h>

extern __thread int other;

static __thread int own __attribute__((tls_model("local-dynamic"))) = 10;
static __thread int zeroed __attribute__((tls_model("local-dynamic")));

__attribute__((noinline)) static int
sum(int add)
{
  zeroed += add;
  return own + zeroed;
}

int
main(void)
{
  other++;
  printf("%d %d\n", other, sum(3));
  return 0;
}
