/* see LICENSE file for copyright and license details */
#define _POSIX_C_SOURCE 200809L

#include "mgint.h"

#if !defined(__NetBSD__) || defined(ARUU_FORCE_POSIX)
locale_t
mg_locale_enter(struct Magic *m)
{
  return m->cloc ? uselocale(m->cloc) : (locale_t)0;
}

void
mg_locale_leave(struct Magic *m, locale_t old)
{
  if (m->cloc)
    uselocale(old);
}
#endif
