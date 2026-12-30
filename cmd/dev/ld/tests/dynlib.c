/* the shared object of a dynamic program: data and a function it offers, a constructor of its own
 * and a name it leaves to the program */
extern int program_value;

int        lib_value = 30;
static int built;

__attribute__((constructor)) static void
build(void)
{
	built = 1;
}

int
lib_sum(void)
{
	return lib_value + program_value + built;
}
