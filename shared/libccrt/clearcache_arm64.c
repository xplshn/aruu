/* clearcache_arm64.c: what __builtin___clear_cache calls, after code was written to memory: the
 * data lines are written back to where instructions are read from, and the instructions read before
 * dropped. every kernel lets a program do both itself */
#include <stdint.h>

void __clear_cache(void *start, void *end);

void
__clear_cache(void *start, void *end)
{
  uintptr_t a, line, from = (uintptr_t)start, to = (uintptr_t)end;
  uint64_t  ctr;

  /* the cache type register: the line sizes in words, and whether each step is needed at all */
  __asm__ __volatile__("mrs %0, ctr_el0" : "=r"(ctr));
  if (!(ctr >> 28 & 1)) {
    line = 4 << (ctr >> 16 & 15);
    for (a = from & ~(line - 1); a < to; a += line)
      __asm__ __volatile__("dc cvau, %0" ::"r"(a) : "memory");
  }
  __asm__ __volatile__("dsb ish" ::: "memory");
  if (!(ctr >> 29 & 1)) {
    line = 4 << (ctr & 15);
    for (a = from & ~(line - 1); a < to; a += line)
      __asm__ __volatile__("ic ivau, %0" ::"r"(a) : "memory");
    __asm__ __volatile__("dsb ish" ::: "memory");
  }
  __asm__ __volatile__("isb" ::: "memory");
}
