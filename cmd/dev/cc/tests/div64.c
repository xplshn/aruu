/* the quotient and the remainder of 64 bit integers, which 32 bit code calls its runtime for */
int
main(void)
{
  static const unsigned long long values[] = {
      1,
      2,
      3,
      7,
      0xffff,
      0x80000000ULL,
      0xffffffffULL,
      1ULL << 32,
      0x1234567890abcdefULL,
      0x8000000000000000ULL,
      0xfffffffffffffffeULL,
      0xffffffffffffffffULL,
  };
  unsigned count = sizeof(values) / sizeof(values[0]), i, j;

  for (i = 0; i < count; ++i)
    for (j = 0; j < count; ++j) {
      volatile unsigned long long n = values[i], d = values[j];
      volatile long long          a = (long long)values[i], b = (long long)values[j];
      unsigned long long          q = n / d, r = n % d;

      if (q * d + r != n || r >= d)
        return __LINE__;
      /* the least value by minus one has no quotient */
      if (a == -a && b == -1)
        continue;
      if ((unsigned long long)(a / b) * (unsigned long long)b + (unsigned long long)(a % b)
          != (unsigned long long)a)
        return __LINE__;
      if (a % b && (a % b < 0) != (a < 0))
        return __LINE__;
    }
  return 0;
}
