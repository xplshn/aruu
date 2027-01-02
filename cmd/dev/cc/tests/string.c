/* string literals that only begin alike stay apart, at every width */
#include <stddef.h>
#include <stdint.h>
#include <uchar.h>
#include "t.h"

int
main(void)
{
  const wchar_t  *a = L"abcdef1", *b = L"abcdef2", *w = L"a";
  const char16_t *c = u"abcdef1", *d = u"abcdef2";
  const char32_t *e = U"abcdef1", *f = U"abcdef2";
  const char     *g = "ab\0cd", *h = "ab\0ce", *n = "a\0\0\0\0\0\0";

  CHECK(a[6] == L'1' && b[6] == L'2');
  CHECK(c[6] == u'1' && d[6] == u'2');
  CHECK(e[6] == U'1' && f[6] == U'2');
  CHECK(g[4] == 'd' && h[4] == 'e');
  CHECK(n[0] == 'a' && w[0] == L'a' && w[1] == 0);
  CHECK(((uintptr_t)w & (sizeof *w - 1)) == 0);
  return 0;
}
