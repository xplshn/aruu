/* see LICENSE file for copyright and license details */
#include "mgint.h"

locale_t
mg_locale_enter(struct Magic *m)
{
  (void)m;
  return (locale_t)0;
}

void
mg_locale_leave(struct Magic *m, locale_t old)
{
  (void)m;
  (void)old;
}
