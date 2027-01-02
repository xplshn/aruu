/* the shared object of a dynamic program: data and a function it offers, a constructor of its own
 * and names it leaves to the program */
extern int          program_value;
extern __thread int program_tls;

__thread int        lib_tls = 5;
static __thread int own_tls = 7;

int        lib_value = 30;
static int built;

__attribute__((constructor)) static void
build(void)
{
  built = 1;
}

/* thread locals: one the program reaches, one of this object and one of the program */
int
lib_threads(void)
{
  return lib_tls + own_tls++ + program_tls;
}

int
lib_sum(void)
{
  return lib_value + program_value + built;
}
