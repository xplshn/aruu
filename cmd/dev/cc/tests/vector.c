/* vector_size: the lanes of a vector, its operators element by element with a scalar operand taken
 * in every lane, comparisons, subscripts, casts, initializers, copies, arguments and results, and
 * the pmovmskb builtins. the program exits with the line of its first failure */

typedef signed char   v16c __attribute__((vector_size(16)));
typedef signed char   v32c __attribute__((vector_size(32)));
typedef int           v4i __attribute__((vector_size(16)));
typedef float         v4f __attribute__((vector_size(16)));
typedef long long     v2l __attribute__((vector_size(16)));
typedef unsigned char vu8 __attribute__((vector_size(8)));
typedef short         vs16 __attribute__((vector_size(32)));

#define CHECK(c)                                                                                   \
  do {                                                                                             \
    if (!(c))                                                                                      \
      return __LINE__;                                                                             \
  } while (0)

static v4i
addv(v4i x, v4i y)
{
  return x + y;
}

static v4i
first(v4i *p)
{
  return *p;
}

int
main(void)
{
  v4i  a = {1, 2, 3, 4}, b = {10, 20, 30, 40}, c, m;
  v4f  f = {1.5f, 2.5f, 3.5f, 4.5f}, g;
  v2l  x, y;
  v16c s, t;
  vu8  u = {1, 2, 3, 4, 5, 6, 7, 8};
  vs16 h;
  v32c big;
  int  i;

  CHECK(sizeof a == 16);
  CHECK(sizeof vs16 == 32);
  CHECK(a[2] == 3);

  c = a + b;
  CHECK(c[0] == 11 && c[3] == 44);
  c = b - a;
  CHECK(c[1] == 18);
  c = a * 2;
  CHECK(c[3] == 8);
  c = 3 + a;
  CHECK(c[0] == 4 && c[2] == 6);
  c = b / a;
  CHECK(c[0] == 10 && c[3] == 10);
  c = b % 7;
  CHECK(c[0] == 3 && c[1] == 6);
  c = a & 1;
  CHECK(c[0] == 1 && c[1] == 0);
  c = a | b;
  CHECK(c[0] == 11 && c[1] == 22);
  c = a ^ b;
  CHECK(c[0] == 11 && c[1] == 22);
  c = a << 2;
  CHECK(c[3] == 16);
  c = b >> 1;
  CHECK(c[0] == 5);
  c = -a;
  CHECK(c[0] == -1 && c[3] == -4);
  c = ~a;
  CHECK(c[0] == -2);
  c = +a;
  CHECK(c[1] == 2);

  c = a;
  c += b;
  CHECK(c[0] == 11);
  c *= 2;
  CHECK(c[0] == 22 && c[1] == 44);

  m = a < b;
  CHECK(m[0] == -1 && m[3] == -1);
  m = a == 2;
  CHECK(m[0] == 0 && m[1] == -1 && m[2] == 0);
  m = a != b;
  CHECK(m[0] == -1);
  m = b >= a;
  CHECK(m[0] == -1);
  m = a > 3;
  CHECK(m[0] == 0 && m[3] == -1);

  a[1] = 9;
  CHECK(a[1] == 9);
  i = 2;
  a[i] += 5;
  CHECK(a[2] == 8);
  CHECK((&a)[0][1] == 9);
  CHECK(first(&a)[1] == 9);
  CHECK(addv(a, b)[0] == 11);
  CHECK(first(&b)[3] == 40);

  x = (v2l){1, 2};
  CHECK(x[1] == 2);
  y = x * 3;
  CHECK(y[0] == 3 && y[1] == 6);
  CHECK(sizeof(v2l) == 16 && (x < y)[0] == -1);
  x = (v2l)a;
  CHECK(x[0] == (1LL | (9LL << 32)));

  {
    v4i z = {0}, w = {5};
    CHECK(z[3] == 0);
    CHECK(w[0] == 5 && w[1] == 0 && w[3] == 0);
    z = w;
    CHECK(z[0] == 5);
    z = addv(w, w);
    CHECK(z[0] == 10);
  }

  /* the lanes of a char vector wrap, as its element type does */
  s = (v16c){127};
  t = s + 1;
  CHECK(t[0] == -128 && t[1] == 1);
  s[15] = -1;
  CHECK(s[15] == -1 && s[14] == 0);

  /* the sign bit of each byte, lane i at bit i */
  s[0] = -1;
  s[5] = -128;
  CHECK(__builtin_ia32_pmovmskb128(s) == (1 | (1 << 5) | (1 << 15)));
  CHECK(__builtin_ia32_pmovmskb128(t) == 1);
  big     = (v32c){0};
  big[31] = -1;
  big[17] = -5;
  CHECK(__builtin_ia32_pmovmskb256(big) == ((1u << 31) | (1u << 17)));

  h = (vs16){1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  CHECK(h[15] == 16 && h[0] == 1);
  CHECK((h + h)[15] == 32);

  g = f * 2;
  CHECK(g[1] == 5.0f && g[3] == 9.0f);
  g = f + 0.5f;
  CHECK(g[0] == 2.0f);
  m = f < g;
  CHECK(m[0] == -1);
  m = g == f;
  CHECK(m[0] == 0);

  u = u / 2;
  CHECK(u[7] == 4 && u[0] == 0);
  CHECK(sizeof u == 8);

  /* lanes named by a mask, taken modulo the lanes there are, of one vector or of two */
  {
    volatile int last = 7;
    v4i          one = {10, 11, 12, 13}, two = {20, 21, 22, 23}, mask = {3, 2, 5, last}, s;
    v4f          reals = {1, 2, 3, 4};

    s = __builtin_shuffle(one, mask);
    CHECK(s[0] == 13 && s[1] == 12 && s[2] == 11 && s[3] == 13);
    s = __builtin_shuffle(one, two, mask);
    CHECK(s[0] == 13 && s[1] == 12 && s[2] == 21 && s[3] == 23);
    one = __builtin_shuffle(one, (v4i){1, 0, 3, 2});
    CHECK(one[0] == 11 && one[1] == 10 && one[2] == 13 && one[3] == 12);
    CHECK(__builtin_shuffle(reals + reals, mask)[0] == 8.0f);
  }

  return 0;
}
