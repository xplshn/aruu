/* statement expressions and __auto_type of the extensions */
#include "t.h"

struct pair {
  int a, b;
};

static int calls;

static int
bump(int v)
{
  calls++;
  return v;
}

#define max(x, y)                                                                                  \
  ({                                                                                               \
    __auto_type x_ = (x);                                                                          \
    __auto_type y_ = (y);                                                                          \
    x_ > y_ ? x_ : y_;                                                                             \
  })

static const __auto_type fixed = 7;

int
main(void)
{
  int                  a = 3, i, sum = 0;
  __auto_type          l = 5L;
  __auto_type          f = 1.5f;
  const unsigned short u = 9;
  __auto_type          v = u;
  struct pair          p;

  CHECK(sizeof(l) == sizeof(long) && sizeof(f) == 4 && sizeof(v) == 2 && fixed == 7);
  v = 10;
  CHECK(v == 10);
  CHECK(
      ({
        1;
        2;
      })
      == 2
  );
  CHECK(max(a, 4) == 4 && max(bump(9), bump(2)) == 9 && calls == 2);
  /* evaluated only where the expression is */
  CHECK(
      (a && ({
         bump(1);
         0;
       })) == 0
      && calls == 3
  );
  CHECK(
      (a || ({
         bump(1);
         1;
       }))
      && calls == 3
  );
  CHECK(
      (a ? ({
        int t = a;
        t + 1;
      })
         : ({ bump(0); }))
          == 4
      && calls == 3
  );
  CHECK(
      max(max(1, ({
                int k = 6;
                k;
              })),
          5)
      == 6
  );
  p = ({
    struct pair q = {1, 2};
    q;
  });
  CHECK(p.a == 1 && p.b == 2);
  CHECK(({ (struct pair){3, 4}; }).b == 4);
  for (i = 0; i < 5; i++)
    sum += ({
      if (i == 3)
        continue;
      if (i == 4)
        break;
      i;
    });
  CHECK(sum == 3);
  CHECK(
      sizeof(({
        a++;
        (char)1;
      })) == 1
      && a == 3
  );
  CHECK(sizeof(__typeof__(({ l; }))) == sizeof(long));
  ({
    goto out;
  again:
    a = 10;
  out:
    if (a == 3)
      goto again;
  });
  CHECK(a == 10);
  return 0;
}
