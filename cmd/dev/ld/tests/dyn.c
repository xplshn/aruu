/* a position independent program that uses a shared object */
#include <pthread.h>
#include <stdio.h>

extern int          lib_value;
extern __thread int lib_tls;
int                 lib_sum(void);
int                 lib_threads(void);

__thread int program_tls = 100;

int        program_value  = 11;
int        kept_to_itself = 1;
static int built;

__attribute__((constructor)) static void
build(void)
{
  built = 1;
}

/* a second thread has its own of each */
static void *
other(void *unused)
{
  lib_tls = 1000;
  printf("%d ", lib_threads());
  return unused;
}

int
main(void)
{
  pthread_t thread;

  printf("%d ", lib_threads());
  lib_tls = 6;
  printf("%d ", lib_threads());
  if (pthread_create(&thread, 0, other, 0) || pthread_join(thread, 0))
    return 1;
  printf("%d %d\n", lib_tls, program_tls);
  printf("%d %d %d %d\n", lib_value, lib_sum(), built, kept_to_itself);
  return 0;
}
