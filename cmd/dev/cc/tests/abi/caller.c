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
	return bad;
}
