/* see LICENSE file for copyright and license details */
#include "../kmap.h"
#include "../util.h"

/* a system kmap has no console backend for: the layouts are still listed
 * and written for xkb, only the console is not set */
int
kmap_load_console(const struct kmap *k)
{
  (void)k;
  weprintf("this system's console takes no layout from kmap\n");
  return -1;
}
