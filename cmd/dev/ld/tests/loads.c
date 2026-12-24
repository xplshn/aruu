/* loads shared.so as any program would and asks it for what it offers */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>

int
main(int argc, char **argv)
{
	void *so = dlopen(argv[argc - 1], RTLD_NOW);
	int (*add)(int, int), (*calls)(void), (*table)(int);

	if (!so) {
		puts(dlerror());
		return 1;
	}
	add = (int (*)(int, int))dlvsym(so, "shared_add", "SHARED_1");
	calls = (int (*)(void))dlsym(so, "shared_calls");
	table = (int (*)(int))dlsym(so, "shared_table");
	if (!add || !calls || !table || dlsym(so, "helper"))
		return 1;
	printf("%d %d ", add(2, 3), calls());
	printf("%d\n", table(0));
	return 0;
}
