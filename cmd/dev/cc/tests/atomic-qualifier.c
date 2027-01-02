/* a plain access to an _Atomic object is an atomic access: the assignment, the compound
 * operators on integers and pointers, ++ and --, and the specifier form, _Atomic(type) */
#define CHECK(x)                                                                                   \
  do {                                                                                             \
    if (!(x))                                                                                      \
      return __LINE__ & 255 ? __LINE__ & 255 : 1;                                                  \
  } while (0)

static _Atomic int g = 5;

static int
plain(void)
{
  _Atomic int a = 5;
  int         b;

  CHECK(a == 5);
  CHECK((a = 7) == 7 && a == 7);
  CHECK((a += 3) == 10 && a == 10);
  CHECK((a -= 4) == 6 && a == 6);
  CHECK((a &= 3) == 2 && a == 2);
  CHECK((a |= 8) == 10 && a == 10);
  CHECK((a ^= 3) == 9 && a == 9);
  CHECK(a++ == 9 && a == 10);
  CHECK(++a == 11 && a == 11);
  CHECK(a-- == 11 && a == 10);
  CHECK(--a == 9 && a == 9);
  b = a;
  CHECK(b == 9 && g == 5);
  return 0;
}

#define WIDTH(name, type)                                                                          \
  static int name(void)                                                                            \
  {                                                                                                \
    _Atomic type x = 100;                                                                          \
    type         e;                                                                                \
                                                                                                   \
    CHECK(x == 100);                                                                               \
    x = 50;                                                                                        \
    CHECK((x += 5) == 55 && x == 55);                                                              \
    CHECK(x++ == 55 && x == 56);                                                                   \
    CHECK((x -= 60) == (type) - 4 && x == (type) - 4);                                             \
    CHECK((x &= 14) == 12 && x == 12);                                                             \
    CHECK((x |= 1) == 13 && x == 13);                                                              \
    CHECK((x ^= 3) == 14 && x == 14);                                                              \
    CHECK(--x == 13 && x == 13);                                                                   \
    e = x;                                                                                         \
    CHECK(e == 13);                                                                                \
    x = (type) - 1;                                                                                \
    CHECK(x == (type) - 1);                                                                        \
    return 0;                                                                                      \
  }

WIDTH(one, signed char)
WIDTH(two, unsigned short)
WIDTH(four, int)
WIDTH(eight, long long)

static int
pointers(void)
{
  static int     table[4] = {1, 2, 3, 4};
  _Atomic(int *) p        = table;

  CHECK(*p == 1);
  p += 2;
  CHECK(*p == 3 && p - table == 2);
  p -= 1;
  CHECK(*p == 2);
  p++;
  CHECK(*p == 3);
  --p;
  CHECK(*p == 2);
  return 0;
}

static int
specifier(void)
{
  _Atomic(int) s = 3;

  CHECK(s == 3);
  s += 2;
  CHECK(s == 5);
  s = 9;
  CHECK(s == 9);
  return 0;
}

static int
member(void)
{
  struct {
    _Atomic long n;
    int          plain;
  } m = {4, 1};

  CHECK(m.n == 4);
  m.n += 1;
  CHECK(m.n == 5 && m.plain == 1);
  return 0;
}

int
main(void)
{
  int r;

  if ((r = plain()) || (r = one()) || (r = two()) || (r = four()) || (r = eight())
      || (r = pointers()) || (r = specifier()) || (r = member()))
    return r;
  return 0;
}
