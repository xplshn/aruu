/* casts to a union, flexible array members given a value and designators
 * that go through a member with no name */
#include <string.h>
#include "t.h"

struct s { int a; struct { int b; int c; }; int d; int e; };
struct s x = { .b = 1, 2, 3, 4 };

union u { long l; int i; char *p; float f; };
static long take(union u v) { return v.l; }

struct flex { int n; int d[]; };
struct flex f = { 3, { 1, 2, 3 } };
struct flex g = { 2, 7, 8 };
struct flex h = { .d = { [2] = 5 }, .n = 1 };
struct str { short n; char s[]; };
struct str t = { 4, "four" };
int after = 42;

int
main(void)
{
	struct s y = { .b = 1, 2, 3, 4 };
	static struct flex local = { 1, { 9, 10 } };
	long big = 5;
	char *p = "p";

	CHECK(x.b == 1 && x.c == 2 && x.d == 3 && x.e == 4);
	CHECK(y.b == 1 && y.c == 2 && y.d == 3 && y.e == 4);
	CHECK(take((union u)big) == 5);
	CHECK(((union u)p).p == p && ((union u)1.5f).f == 1.5f);
	CHECK(f.n == 3 && f.d[0] == 1 && f.d[2] == 3);
	CHECK(g.d[0] == 7 && g.d[1] == 8);
	CHECK(h.n == 1 && h.d[0] == 0 && h.d[2] == 5);
	CHECK(t.n == 4 && !strcmp(t.s, "four"));
	CHECK(local.d[1] == 10 && sizeof(local) == sizeof(int));
	CHECK(after == 42);
	return 0;
}
