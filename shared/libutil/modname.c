/* see LICENSE file for copyright and license details */
#include "../modname.h"

#include <string.h>

void
module_name(char *dst, const char *src)
{
  const char *base;
  int         i;

  base = strrchr(src, '/');
  if (base)
    base++;
  else
    base = src;

  for (i = 0; i < MODULE_NAME_MAX - 1 && base[i] && base[i] != '.'; i++)
    dst[i] = (base[i] == '-') ? '_' : base[i];
  dst[i] = '\0';
}
