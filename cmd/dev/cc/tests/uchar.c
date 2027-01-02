/* plain char takes the signedness asked for */
#include <limits.h>
#include "t.h"

int
main(void)
{
  char c    = -1;
  int  sign = (char)-1 < 0;
#ifdef __CHAR_UNSIGNED__
  CHECK(!sign && c == 255 && CHAR_MIN == 0);
#else
  CHECK(sign && c == -1 && CHAR_MIN < 0);
#endif
  CHECK(('\xff' < 0) == sign);
#if '\xff' < 0
  CHECK(sign);
#else
  CHECK(!sign);
#endif
  return 0;
}
