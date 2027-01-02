/* clearcache_linux_riscv64.c: what __builtin___clear_cache calls. fence.i reaches the hart it runs
 * on only, and a program moves between them, so linux does it for all: riscv_flush_icache(start,
 * end, 0) */
void __clear_cache(void *start, void *end);

void
__clear_cache(void *start, void *end)
{
  register void *a0 __asm__("a0") = start;
  register void *a1 __asm__("a1") = end;
  register long  a2 __asm__("a2") = 0;
  register long  nr __asm__("a7") = 259;

  __asm__ __volatile__("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(nr) : "memory");
}
