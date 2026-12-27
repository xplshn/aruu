/* the atomic builtins, and what stdatomic.h makes of them */
#include <stdatomic.h>

#define CHECK(x)         \
	do {             \
		if (!(x)) \
			return __LINE__ & 255 ? __LINE__ & 255 : 1; \
	} while (0)

#define WIDTH(name, type)                                              \
	static int name(void)                                          \
	{                                                              \
		_Atomic type x, y;                                     \
		type         e;                                        \
                                                                       \
		atomic_init(&x, (type)-3);                             \
		atomic_init(&y, 7);                                    \
		CHECK(atomic_load(&x) == (type)-3);                    \
		atomic_store(&x, 100);                                 \
		CHECK(x == 100 && y == 7);                             \
		CHECK(atomic_exchange(&x, 50) == 100 && x == 50);      \
		CHECK(atomic_fetch_add(&x, 5) == 50 && x == 55);       \
		CHECK(atomic_fetch_sub(&x, 60) == 55 && x == (type)-5); \
		CHECK(atomic_fetch_and(&x, 12) == (type)-5 && x == 8); \
		CHECK(atomic_fetch_or(&x, 3) == 8 && x == 11);         \
		CHECK(atomic_fetch_xor(&x, 2) == 11 && x == 9);        \
		e = 8;                                                 \
		CHECK(!atomic_compare_exchange_strong(&x, &e, 1));     \
		CHECK(e == 9 && x == 9);                               \
		CHECK(atomic_compare_exchange_strong(&x, &e, 1));      \
		CHECK(e == 9 && x == 1 && y == 7);                     \
		return 0;                                              \
	}

/* the memory orders are predefined, and the builtins take them without stdatomic.h */
static int
orders(void)
{
	int v = 3;

	CHECK(__ATOMIC_SEQ_CST == 5 && __ATOMIC_RELAXED == 0);
	CHECK(__atomic_load_n(&v, __ATOMIC_SEQ_CST) == 3);
	__atomic_store_n(&v, 4, __ATOMIC_RELEASE);
	CHECK(__atomic_fetch_add(&v, 1, __ATOMIC_ACQ_REL) == 4 && v == 5);
	return 0;
}

WIDTH(one, signed char)
WIDTH(two, unsigned short)
WIDTH(four, int)
WIDTH(eight, long long)

int
main(void)
{
	static int        table[4] = {1, 2, 3, 4};
	static int *_Atomic p      = table;
	atomic_flag       f        = ATOMIC_FLAG_INIT;
	int               r;

	if ((r = one()) || (r = two()) || (r = four()) || (r = eight()) || (r = orders()))
		return r;
	atomic_thread_fence(memory_order_seq_cst);
	atomic_signal_fence(memory_order_seq_cst);
	__sync_synchronize();
	atomic_store(&p, table + 2);
	CHECK(*atomic_load(&p) == 3);
	CHECK(!atomic_flag_test_and_set(&f));
	CHECK(atomic_flag_test_and_set(&f));
	atomic_flag_clear(&f);
	CHECK(!atomic_flag_test_and_set(&f));
	return 0;
}
