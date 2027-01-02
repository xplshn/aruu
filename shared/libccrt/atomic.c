/* see LICENSE file for copyright and license details */

/* the atomic objects no instruction moves, as a struct of 12 bytes or a long double: each is behind
 * the lock of its address. cc calls these by the names every compiler for unix does, which its
 * builtins also go by, so they are defined under names of their own */
static unsigned char locks[64];

static unsigned char *
take(const volatile void *obj)
{
  unsigned char *l = &locks[((__UINTPTR_TYPE__)obj >> 4) % sizeof locks];

  while (__atomic_test_and_set(l, __ATOMIC_ACQUIRE))
    ;
  return l;
}

static void
copy(void *to, const void *from, __SIZE_TYPE__ n)
{
  unsigned char       *t = to;
  const unsigned char *s = from;

  while (n--)
    *t++ = *s++;
}

void
ccrt_atomic_load(__SIZE_TYPE__ n, const void *obj, void *ret, int order) __asm__("__atomic_load");
void
ccrt_atomic_load(__SIZE_TYPE__ n, const void *obj, void *ret, int order)
{
  unsigned char *l = take(obj);

  (void)order;
  copy(ret, obj, n);
  __atomic_clear(l, __ATOMIC_RELEASE);
}

void
ccrt_atomic_store(__SIZE_TYPE__ n, void *obj, const void *val, int order) __asm__("__atomic_store");
void
ccrt_atomic_store(__SIZE_TYPE__ n, void *obj, const void *val, int order)
{
  unsigned char *l = take(obj);

  (void)order;
  copy(obj, val, n);
  __atomic_clear(l, __ATOMIC_RELEASE);
}

void ccrt_atomic_exchange(
    __SIZE_TYPE__ n, void *obj, const void *val, void *ret, int order
) __asm__("__atomic_exchange");
void
ccrt_atomic_exchange(__SIZE_TYPE__ n, void *obj, const void *val, void *ret, int order)
{
  unsigned char *l = take(obj);

  (void)order;
  copy(ret, obj, n);
  copy(obj, val, n);
  __atomic_clear(l, __ATOMIC_RELEASE);
}

_Bool ccrt_atomic_compare_exchange(
    __SIZE_TYPE__ n, void *obj, void *expected, const void *desired, int success, int failure
) __asm__("__atomic_compare_exchange");
_Bool
ccrt_atomic_compare_exchange(
    __SIZE_TYPE__ n, void *obj, void *expected, const void *desired, int success, int failure
)
{
  unsigned char       *l = take(obj);
  const unsigned char *a = obj, *b = expected;
  __SIZE_TYPE__        i;

  (void)success;
  (void)failure;
  for (i = 0; i < n && a[i] == b[i]; i++)
    ;
  if (i == n)
    copy(obj, desired, n);
  else
    copy(expected, obj, n);
  __atomic_clear(l, __ATOMIC_RELEASE);
  return i == n;
}
