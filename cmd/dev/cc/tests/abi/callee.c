#include "abi.h"

v4i
rv4i(v4i a)
{
  return a + 1;
}
v4f
rv4f(v4f a)
{
  return a * 2.0f;
}
v2l
rv2l(v2l a)
{
  return a - 1;
}
int
mixed(int a, v4i v, double d, v4f f, long b, v2l w, char c)
{
  return a + v[0] + v[1] + v[2] + v[3] + (int)d + (int)f[3] + (int)b + (int)w[1] + c;
}
int
many(v4i a, v4i b, v4i c, v4i d, v4i e, v4i f, v4i g, v4i h, v4i i, v4i j)
{
  return a[0] + b[1] + c[2] + d[3] + e[0] + f[1] + g[2] + h[3] + i[0] + j[3];
}
v4i
pair(v4i a, int k, v4i b)
{
  return a * k + b;
}

v8i
rv8i(v8i a)
{
  return a * 2;
}
int
stack8(int k, v8i a, v8i b, double d, v8i c, v8i e)
{
  return k + a[0] + b[7] + (int)d + c[3] + e[5];
}

v16i
rv16i(v16i a)
{
  return a * 3;
}
int
straddle(v4i a, v4i b, v8i c, v4i d)
{
  return a[0] + b[1] + c[2] + c[6] + d[3];
}
int
held(int k, struct held4 a, int m, struct held8 b, int z)
{
  return k + a.v[3] + m + b.v[7] + z;
}
struct held4
rheld4(struct held4 a)
{
  a.v = a.v + 1;
  return a;
}
int
unions(union word a, union quads b, union longs c, struct pairs d, int k)
{
  return a.v[3] + (int)b.f[3] + c.v[3] + d.y[1] + k;
}
struct held8
rheld(struct held8 a)
{
  a.v = a.v + 1;
  return a;
}
v2i
rv2i(v2i a)
{
  return a + 1;
}
v2f
rv2f(v2f a)
{
  return a * 2;
}
v2s
rv2s(v2s a)
{
  return a + 1;
}
v1l
rv1l(v1l a)
{
  return a + 1;
}
v1d
rv1d(v1d a)
{
  return a * 2;
}
int
small(int k, v2i a, v2f b, v2s c, v1l d, v1d e, v2f f, v2i g, v2s h, v2f i, v4i j)
{
  return k == 1 && a[0] == 2 && a[1] == 3 && b[0] == 4 && b[1] == 5 && c[0] == 6 && c[1] == 7
         && d[0] == 8 && e[0] == 9 && f[0] == 10 && f[1] == 11 && g[0] == 12 && g[1] == 13
         && h[0] == 14 && h[1] == 15 && i[0] == 16 && i[1] == 17 && j[0] == 18 && j[3] == 21;
}
