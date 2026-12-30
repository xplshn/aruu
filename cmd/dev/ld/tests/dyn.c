/* a position independent program that uses a shared object */
#include <stdio.h>

extern int lib_value;
int        lib_sum(void);

int        program_value = 11;
int        kept_to_itself = 1;
static int built;

__attribute__((constructor)) static void
build(void)
{
	built = 1;
}

int
main(void)
{
	printf("%d %d %d %d\n", lib_value, lib_sum(), built, kept_to_itself);
	return 0;
}
