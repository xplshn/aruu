#include "abi.h"

static int bad;
#define CHECK(c) do { if (!(c)) { bad++; } } while (0)

int main(void)
{
	v4i a = {1, 2, 3, 4}, r;
	v4f f = {1.0f, 2.0f, 3.0f, 4.0f}, g;
	v2l w = {10, 20}, x;
	int i;

	r = rv4i(a);
	for (i = 0; i < 4; i++)
		CHECK(r[i] == a[i] + 1);
	g = rv4f(f);
	for (i = 0; i < 4; i++)
		CHECK(g[i] == f[i] * 2.0f);
	x = rv2l(w);
	CHECK(x[0] == 9 && x[1] == 19);
	CHECK(mixed(100, a, 7.0, f, 1000, w, 5) == 100 + 10 + 7 + 4 + 1000 + 20 + 5);
	CHECK(many(a, a, a, a, a, a, a, a, a, a) == 1 + 2 + 3 + 4 + 1 + 2 + 3 + 4 + 1 + 4);
	r = pair(a, 3, a);
	for (i = 0; i < 4; i++)
		CHECK(r[i] == a[i] * 3 + a[i]);
	{
		v8i p = {1, 2, 3, 4, 5, 6, 7, 8}, q;
		q = rv8i(p);
		for (i = 0; i < 8; i++)
			CHECK(q[i] == p[i] * 2);
		CHECK(stack8(7, p, p, 9.0, p, p) == 7 + 1 + 8 + 9 + 4 + 6);
		/* the halves of p are on both sides of the last register */
		CHECK(straddle(a, a, p, a) == 1 + 2 + 3 + 7 + 4);
	}
	{
		v16i p = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}, q;
		struct held4 h = {{1, 2, 3, 4}};
		struct held8 j = {{1, 2, 3, 4, 5, 6, 7, 8}};
		q = rv16i(p);
		for (i = 0; i < 16; i++)
			CHECK(q[i] == p[i] * 3);
		CHECK(held(100, h, 200, j, 300) == 100 + 4 + 200 + 8 + 300);
		{
			union word w = {{1, 2, 3, 4}};
			union quads s = {{1, 2, 3, 4}};
			union longs l = {{1, 2, 3, 4}};
			struct pairs d = {{1, 2}, {3, 4}};
			CHECK(unions(w, s, l, d, 100) == 4 + 4 + 4 + 4 + 100);
			h = rheld4(h);
			CHECK(h.v[0] == 2 && h.v[3] == 5);
		}
		j = rheld(j);
		CHECK(j.v[0] == 2 && j.v[7] == 9);
	}
	return bad;
}
