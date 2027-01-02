/* "#pragma pack" and its stack */
#include <stddef.h>
#include "t.h"

struct plain {
  char      c;
  int       i;
  long long l;
};

#pragma pack(push, 1)
struct one {
  char      c;
  int       i;
  long long l;
  int       b : 3;
  int       w : 20;
};
#pragma pack(push, 4)
struct four {
  char      c;
  int       i;
  long long l;
  char      d;
};
#pragma pack(push)
#pragma pack(2)
struct two {
  char      c;
  long long l;
  char      d[3];
};
#pragma pack(pop)
struct again {
  char      c;
  long long l;
};
#pragma pack(pop)
struct back {
  char c;
  int  i;
};
#pragma pack(pop)
struct after {
  char      c;
  int       i;
  long long l;
};

_Pragma("pack(2)") struct op {
  char c;
  int  i;
};
#pragma pack()
struct none {
  char c;
  int  i;
};

int
main(void)
{
  struct one o = {1, 2, 3, 3, 1000};

  CHECK(sizeof(struct plain) == 16 && offsetof(struct plain, l) == 8);
  CHECK(offsetof(struct one, i) == 1 && offsetof(struct one, l) == 5);
  CHECK(sizeof(struct one) == 16);
  CHECK(o.i == 2 && o.l == 3 && o.b == 3 && o.w == 1000);
  CHECK(offsetof(struct four, l) == 8 && sizeof(struct four) == 20);
  CHECK(offsetof(struct two, l) == 2 && sizeof(struct two) == 14);
  CHECK(offsetof(struct again, l) == 4 && sizeof(struct again) == 12);
  CHECK(sizeof(struct back) == 5);
  CHECK(sizeof(struct after) == 16);
  CHECK(sizeof(struct op) == 6 && sizeof(struct none) == 8);
  return 0;
}
