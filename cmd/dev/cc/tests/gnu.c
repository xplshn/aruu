#include "t.h"

struct none {};
struct between {
	int a;
	struct none n;
	int b;
};

static struct none
pass(struct none x)
{
	return x;
}

static int
empty_structs(void)
{
	struct none a, b;

	a = b;
	a = pass(a);
	CHECK(sizeof(struct none) == 0);
	CHECK(sizeof(struct between) == 2 * sizeof(int));
	return 0;
}

int
main(void)
{
	int r;

	if ((r = empty_structs()))
		return r;
	return 0;
}
