/* div64.c: the quotient and the remainder of 64 bit integers, which code of a 32 bit machine calls.
 * the low half is divided by shifts and subtractions, for a division of 64 bits here would call
 * itself */

/* each program and library links its own copy, so none is exported for another to call */
#pragma GCC visibility push(hidden)

unsigned long long __udivdi3(unsigned long long, unsigned long long);
unsigned long long __umoddi3(unsigned long long, unsigned long long);
long long          __divdi3(long long, long long);
long long          __moddi3(long long, long long);

static unsigned long long
divide(unsigned long long n, unsigned long long d, unsigned long long *rem)
{
  unsigned           high = n >> 32;
  unsigned long long q = 0, r = high, carry;
  int                i;

  /* a divisor of 32 bits takes the high half by the division of the machine, which also traps on
   * zero */
  if (!(d >> 32)) {
    q = (unsigned long long)(high / (unsigned)d) << 32;
    r = high % (unsigned)d;
  }
  for (i = 31; i >= 0; --i) {
    carry = r >> 63;
    r     = r << 1 | (n >> i & 1);
    if (carry || r >= d) {
      r -= d;
      q |= 1ULL << i;
    }
  }
  *rem = r;
  return q;
}

static unsigned long long
magnitude(long long v)
{
  return v < 0 ? 0ULL - (unsigned long long)v : (unsigned long long)v;
}

unsigned long long
__udivdi3(unsigned long long n, unsigned long long d)
{
  unsigned long long r;

  return divide(n, d, &r);
}

unsigned long long
__umoddi3(unsigned long long n, unsigned long long d)
{
  unsigned long long r;

  divide(n, d, &r);
  return r;
}

long long
__divdi3(long long n, long long d)
{
  unsigned long long r, q = divide(magnitude(n), magnitude(d), &r);

  return (long long)((n < 0) != (d < 0) ? 0ULL - q : q);
}

/* the remainder has the sign of what is divided */
long long
__moddi3(long long n, long long d)
{
  unsigned long long r;

  divide(magnitude(n), magnitude(d), &r);
  return (long long)(n < 0 ? 0ULL - r : r);
}
