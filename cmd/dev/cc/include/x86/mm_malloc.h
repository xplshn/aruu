/* mm_malloc.h: memory aligned as the vectors want it */
#ifndef _MM_MALLOC_H
#define _MM_MALLOC_H

#include <stdlib.h>

static __inline__ void *__attribute__((__unused__))
_mm_malloc(size_t size, size_t align)
{
  void *p;

  if (align < sizeof(void *))
    align = sizeof(void *);
  return posix_memalign(&p, align, size) ? NULL : p;
}

static __inline__ void __attribute__((__unused__))
_mm_free(void *p)
{
  free(p);
}

#endif
