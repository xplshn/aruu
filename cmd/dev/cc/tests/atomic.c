/* the atomic builtins, and what stdatomic.h makes of them */
#include <stdatomic.h>
#include <stddef.h>

#define CHECK(x)                                                                                   \
  do {                                                                                             \
    if (!(x))                                                                                      \
      return __LINE__ & 255 ? __LINE__ & 255 : 1;                                                  \
  } while (0)

#define WIDTH(name, type)                                                                          \
  static int name(void)                                                                            \
  {                                                                                                \
    _Atomic type x, y;                                                                             \
    type         e;                                                                                \
                                                                                                   \
    atomic_init(&x, (type) - 3);                                                                   \
    atomic_init(&y, 7);                                                                            \
    CHECK(atomic_load(&x) == (type) - 3);                                                          \
    atomic_store(&x, 100);                                                                         \
    CHECK(x == 100 && y == 7);                                                                     \
    CHECK(atomic_exchange(&x, 50) == 100 && x == 50);                                              \
    CHECK(atomic_fetch_add(&x, 5) == 50 && x == 55);                                               \
    CHECK(atomic_fetch_sub(&x, 60) == 55 && x == (type) - 5);                                      \
    CHECK(atomic_fetch_and(&x, 12) == (type) - 5 && x == 8);                                       \
    CHECK(atomic_fetch_or(&x, 3) == 8 && x == 11);                                                 \
    CHECK(atomic_fetch_xor(&x, 2) == 11 && x == 9);                                                \
    e = 8;                                                                                         \
    CHECK(!atomic_compare_exchange_strong(&x, &e, 1));                                             \
    CHECK(e == 9 && x == 9);                                                                       \
    CHECK(atomic_compare_exchange_strong(&x, &e, 1));                                              \
    CHECK(e == 9 && x == 1 && y == 7);                                                             \
    return 0;                                                                                      \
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

/* the forms that take their values by pointer move a struct as they do an integer */
static int
pointed(void)
{
  static struct pair {
    int a, b;
  } g = {1, 2}, o, n = {3, 4};
  short v = 5, w = 6, old = 0;

  __atomic_load(&g, &o, __ATOMIC_SEQ_CST);
  CHECK(o.a == 1 && o.b == 2);
  __atomic_store(&g, &n, __ATOMIC_RELEASE);
  CHECK(g.a == 3 && g.b == 4);
  __atomic_exchange(&g, &o, &n, __ATOMIC_SEQ_CST);
  CHECK(n.a == 3 && n.b == 4 && g.a == 1 && g.b == 2);
  __atomic_exchange(&v, &w, &old, __ATOMIC_SEQ_CST);
  CHECK(old == 5 && v == 6);
  CHECK(!__atomic_compare_exchange(&v, &old, &w, 0, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
  CHECK(old == 6);
  CHECK(__atomic_compare_exchange(&v, &old, &w, 1, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
  return 0;
}

static int
nand(void)
{
  signed char c = 12;
  int         i = 12;
  long        l = 12;

  CHECK(__atomic_fetch_nand(&c, 10, __ATOMIC_SEQ_CST) == 12 && c == (signed char)~8);
  CHECK(__atomic_nand_fetch(&i, 10, __ATOMIC_SEQ_CST) == ~8 && i == ~8);
  CHECK(__sync_fetch_and_nand(&l, 10) == 12 && l == ~8L);
  CHECK(__sync_nand_and_fetch(&l, -1) == 8);
  return 0;
}

/* __atomic and __sync work on a pointer in bytes, stdatomic.h in objects */
static int
pointers(void)
{
  static long  table[8];
  static long *p         = table;
  static long *_Atomic a = table;

  CHECK(__atomic_fetch_add(&p, 2 * sizeof(long), __ATOMIC_SEQ_CST) == table && p == table + 2);
  CHECK(__atomic_sub_fetch(&p, sizeof(long), __ATOMIC_SEQ_CST) == table + 1);
  CHECK(__sync_add_and_fetch(&p, sizeof(long)) == table + 2);
  CHECK(atomic_fetch_add(&a, 3) == table && atomic_load(&a) == table + 3);
  CHECK(atomic_fetch_sub_explicit(&a, 1, memory_order_relaxed) == table + 3);
  CHECK(atomic_load(&a) == table + 2);
  return 0;
}

static int
sync_forms(void)
{
  int           v = 1;
  unsigned char f = 0;

  CHECK(__sync_fetch_and_add(&v, 2) == 1 && v == 3);
  CHECK(__sync_sub_and_fetch(&v, 1) == 2);
  CHECK(__sync_fetch_and_or(&v, 4) == 2 && __sync_and_and_fetch(&v, 4) == 4);
  CHECK(__sync_fetch_and_xor(&v, 5) == 4 && v == 1);
  CHECK(!__sync_bool_compare_and_swap(&v, 2, 9) && v == 1);
  CHECK(__sync_bool_compare_and_swap(&v, 1, 9) && v == 9);
  CHECK(__sync_val_compare_and_swap(&v, 1, 7) == 9 && v == 9);
  CHECK(__sync_val_compare_and_swap(&v, 9, 7) == 9 && v == 7);
  CHECK(__sync_lock_test_and_set(&v, 1) == 7 && v == 1);
  __sync_lock_release(&v);
  CHECK(v == 0);
  CHECK(!__atomic_test_and_set(&f, __ATOMIC_SEQ_CST));
  CHECK(__atomic_test_and_set(&f, __ATOMIC_SEQ_CST) && f == 1);
  __atomic_clear(&f, __ATOMIC_RELEASE);
  CHECK(f == 0);
  CHECK(__atomic_always_lock_free(sizeof(long), 0) && __atomic_is_lock_free(2, &v));
  CHECK(!__atomic_always_lock_free(3, 0));
  return 0;
}

/* a floating type, and every compound assignment, which no one instruction does */
static int
floating(void)
{
  static _Atomic float       f = 1.5f;
  static _Atomic double      d = 2.0;
  static _Atomic long double l = 1.0L;
  double                     x = 0, y = 7;
  float                      was;

  f += 2.5f;
  CHECK(f == 4.0f && f++ == 4.0f && f == 5.0f && --f == 4.0f);
  d *= 3.0;
  d /= 4;
  d -= 0.5;
  CHECK(d == 1.0 && ++d == 2.0);
  l += 2;
  CHECK(l-- == 3.0L && l == 2.0L);
  was = atomic_exchange(&f, 9.0f);
  CHECK(was == 4.0f && atomic_load(&f) == 9.0f);
  atomic_store(&d, y);
  __atomic_load(&d, &x, __ATOMIC_SEQ_CST);
  CHECK(x == 7);
  x = 7;
  CHECK(atomic_compare_exchange_strong(&d, &x, 8) && d == 8);
  CHECK(!atomic_compare_exchange_strong(&d, &x, 9) && x == 8 && d == 8);
  return 0;
}

static int
compound(void)
{
  static atomic_int  i = 6;
  static atomic_bool b;
  static atomic_char c = 100;

  i *= 7;
  i /= 2;
  i %= 11;
  i <<= 4;
  i >>= 1;
  CHECK(i == 80);
  i += 1.5;
  CHECK(i == 81);
  c *= 2;
  CHECK(c == (char)200);
  CHECK(b++ == 0 && b == 1);
  b += 1;
  CHECK(b == 1 && --b == 0);
  return 0;
}

/* an aggregate of a size an instruction moves, and of sizes that take the lock */
static int
aggregates(void)
{
  struct three {
    char c[3];
  } a3 = {{1, 2, 3}}, b3;
  struct two_ints {
    int a, b;
  } a8 = {1, 2}, b8;
  struct big {
    long v[4];
  } a32 = {{1, 2, 3, 4}}, b32, e32;
  static _Atomic struct three    s3;
  static _Atomic struct two_ints s8;
  static _Atomic struct big      s32;
  struct holder {
    char                    c;
    _Atomic struct two_ints s;
  };

  CHECK(sizeof(atomic_size_t) == sizeof(size_t) && sizeof(atomic_int_fast64_t) >= 8);
  CHECK(ATOMIC_INT_LOCK_FREE == 2 && ATOMIC_POINTER_LOCK_FREE == 2 && kill_dependency(3) == 3);
  CHECK(offsetof(struct holder, s) == 8);
  CHECK(atomic_is_lock_free(&s8) && !atomic_is_lock_free(&s32));
  s3 = a3;
  b3 = s3;
  CHECK(b3.c[0] == 1 && b3.c[2] == 3);
  atomic_store(&s8, a8);
  b8 = atomic_load(&s8);
  CHECK(b8.a == 1 && b8.b == 2);
  s32 = a32;
  b32 = s32;
  CHECK(b32.v[0] == 1 && b32.v[3] == 4);
  b32.v[0] = 9;
  e32      = atomic_exchange(&s32, b32);
  CHECK(e32.v[0] == 1 && atomic_load(&s32).v[0] == 9);
  CHECK(!atomic_compare_exchange_strong(&s32, &e32, a32) && e32.v[0] == 9);
  CHECK(atomic_compare_exchange_strong(&s32, &e32, a32) && atomic_load(&s32).v[0] == 1);
  return 0;
}

WIDTH(one, signed char)
WIDTH(two, unsigned short)
WIDTH(four, int)
WIDTH(eight, long long)

int
main(void)
{
  static int table[4]   = {1, 2, 3, 4};
  static int *_Atomic p = table;
  atomic_flag f         = ATOMIC_FLAG_INIT;
  int         r;

  if ((r = one()) || (r = two()) || (r = four()) || (r = eight()) || (r = orders()))
    return r;
  if ((r = pointed()) || (r = nand()) || (r = pointers()) || (r = sync_forms()) || (r = floating())
      || (r = compound()) || (r = aggregates()))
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
