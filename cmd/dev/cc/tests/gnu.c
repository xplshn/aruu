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

static int
overflow(void)
{
	volatile int big = 2147483647;
	volatile unsigned long word = -1ul;
	volatile long long low = -9223372036854775807LL - 1;
	int i;
	unsigned long u;
	long long ll;
	signed char c;

	CHECK(__builtin_add_overflow(big, 1, &i) && i == -2147483647 - 1);
	CHECK(!__builtin_add_overflow(big, -1, &i) && i == 2147483646);
	CHECK(__builtin_add_overflow(word, 1, &u) && u == 0);
	CHECK(__builtin_sub_overflow(0u, 1u, &u) && u == -1ul);
	CHECK(!__builtin_sub_overflow(0u, 1u, &i) && i == -1);
	CHECK(__builtin_mul_overflow(word, 2, &u) && u == -2ul);
	CHECK(__builtin_mul_overflow(low, -1, &ll) && ll == low);
	CHECK(__builtin_mul_overflow(big, big, &i) && i == 1);
	CHECK(__builtin_add_overflow(100, 100, &c) && c == -56);
	CHECK(__builtin_mul_overflow_p(big, 2, (int)0));
	CHECK(!__builtin_mul_overflow_p(big, 2, (long)0));
	return 0;
}

static int folded[__builtin_popcount(7) + __builtin_ctz(8) + __builtin_ffs(16)];

static int
bits(void)
{
	volatile unsigned x = 0x00f00000;
	volatile unsigned long y = 1ul << 40;
	volatile int minus = -1;

	CHECK(sizeof(folded) == 11 * sizeof(int));
	CHECK(__builtin_clz(x) == 8 && __builtin_ctz(x) == 20 && __builtin_ffs(x) == 21);
	CHECK(__builtin_popcount(x) == 4 && __builtin_parity(x) == 0);
	CHECK(__builtin_clzl(y) == 23 && __builtin_ctzll(y) == 40);
	CHECK(__builtin_ffs(x - x) == 0 && __builtin_ffsl(minus) == 1);
	CHECK(__builtin_clrsb(minus) == 31 && __builtin_clrsbl(y) == 22);
	CHECK(__builtin_bswap16(x >> 8) == 0x00f0);
	CHECK(__builtin_bswap32(x) == 0x0000f000);
	CHECK(__builtin_bswap64(y) == 0x0000000000010000);
	return 0;
}

static int evaluated;

static int
counted(int v)
{
	++evaluated;
	return v;
}

static int
other_builtins(void)
{
	volatile double zero = 0, one = 1;
	char buf[8];
	int i;

	CHECK(__builtin_choose_expr(1, 2, "no") == 2);
	CHECK(sizeof(__builtin_choose_expr(0, 1, 2.0)) == sizeof(double));
	CHECK(__builtin_isnan(zero / zero) && !__builtin_isnan(one));
	CHECK(__builtin_isinf(one / zero) && __builtin_isinf(-one / zero) && !__builtin_isinf(one));
	CHECK(__builtin_isfinite(one) && !__builtin_isfinite(__builtin_inf()));
	__builtin_memcpy(buf, "seven", 6);
	CHECK(__builtin_strlen(buf) == 5 && __builtin_memcmp(buf, "seven", 5) == 0);
	CHECK(__builtin_expect(counted(3), 3) == 3 && evaluated == 1);
	__builtin_prefetch(buf + counted(0), 0, 1);
	CHECK(evaluated == 2);
	CHECK(__builtin_object_size(buf, 0) == (__SIZE_TYPE__)-1 || __builtin_object_size(buf, 0) == 8);
	/* a loop over temporaries of 128 bits takes no new stack each round */
	for (i = 0; i < 1000000; ++i) {
		unsigned long r;

		if (__builtin_mul_overflow((unsigned long)i, 3ul, &r))
			return 1;
	}
	return 0;
}

int
main(void)
{
	int r;

	if ((r = empty_structs()) || (r = overflow()) || (r = bits()) || (r = other_builtins()))
		return r;
	return 0;
}
