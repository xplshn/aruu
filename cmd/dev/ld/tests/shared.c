/* a shared object whose stored addresses move with it */
static int calls;
static int base = 40;

int
helper(int a)
{
  return a + ++calls;
}

/* a pointer in data, one in read only after relocation, and one to nowhere */
int *shared_base                      = &base;
static int (*const shared_ops[])(int) = {helper};
extern int nowhere(void) __attribute__((weak));

int
shared_table(int i)
{
  return shared_ops[i](*shared_base) + (nowhere ? nowhere() : 0);
}

int
shared_add(int a, int b)
{
  return helper(a) + b;
}

int
shared_calls(void)
{
  return calls;
}
