/* loads shared.so, and user.so which is linked against it, as any program
 * would and asks them for what they offer */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>

int
main(int argc, char **argv)
{
  void *so = argc == 3 ? dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL) : NULL, *user;
  int (*add)(int, int), (*calls)(void), (*table)(int), (*sum)(void);

  if (!so) {
    puts(dlerror());
    return 1;
  }
  add   = (int (*)(int, int))dlvsym(so, "shared_add", "SHARED_1");
  calls = (int (*)(void))dlsym(so, "shared_calls");
  table = (int (*)(int))dlsym(so, "shared_table");
  if (!add || !calls || !table || dlsym(so, "helper"))
    return 1;
  printf("%d %d ", add(2, 3), calls());
  printf("%d ", table(0));
  user = dlopen(argv[2], RTLD_NOW);
  if (!user || !(sum = (int (*)(void))dlsym(user, "user_sum"))) {
    puts(dlerror());
    return 1;
  }
  printf("%d\n", sum());
  return 0;
}
