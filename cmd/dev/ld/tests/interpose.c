/* takes the place of names of preempt.c */
#include <stdio.h>

int          listed  = 100;
int          pair[2] = {80, 90};
__thread int marked  = 500;
int          reads(int);

int
offered(int v)
{
  return v + 1000;
}

int
main(void)
{
  for (int i = 0; i < 5; ++i)
    printf("%d ", reads(i));
  printf("\n");
  return 0;
}
