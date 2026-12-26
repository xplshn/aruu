#include "abi.h"

v4i rv4i(v4i a) { return a + 1; }
v4f rv4f(v4f a) { return a * 2.0f; }
v2l rv2l(v2l a) { return a - 1; }
int mixed(int a, v4i v, double d, v4f f, long b, v2l w, char c)
{
	return a + v[0] + v[1] + v[2] + v[3] + (int)d + (int)f[3] + (int)b + (int)w[1] + c;
}
int many(v4i a, v4i b, v4i c, v4i d, v4i e, v4i f, v4i g, v4i h, v4i i, v4i j)
{
	return a[0] + b[1] + c[2] + d[3] + e[0] + f[1] + g[2] + h[3] + i[0] + j[3];
}
v4i pair(v4i a, int k, v4i b)
{
	return a * k + b;
}

v8i rv8i(v8i a) { return a * 2; }
int stack8(int k, v8i a, v8i b, double d, v8i c, v8i e)
{
	return k + a[0] + b[7] + (int)d + c[3] + e[5];
}
