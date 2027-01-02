#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "t.h"

static int
cmp(const void *a, const void *b)
{
  return *(const int *)a - *(const int *)b;
}

int
main(void)
{
  int   v[] = {5, 1, 4, 2, 3};
  char  buf[64], *p;
  FILE *f;

  qsort(v, 5, sizeof v[0], cmp);
  CHECK(v[0] == 1 && v[4] == 5);
  snprintf(buf, sizeof buf, "%d %s %.2f %ld %zu", 7, "x", 1.5, -2L, sizeof(int));
  CHECK(strcmp(buf, "7 x 1.50 -2 4") == 0);
  p = malloc(16);
  CHECK(p != NULL);
  memcpy(p, "abc", 4);
  CHECK(strlen(p) == 3 && toupper(p[0]) == 'A' && isdigit('7'));
  free(p);
  errno = 0;
  f     = fopen("/nonexistent", "r");
  CHECK(f == NULL && errno != 0);
  CHECK(strtol("0x1f", NULL, 0) == 31 && (SIZE_MAX > UINT32_MAX) == (sizeof(void *) > 4));
  return 0;
}
