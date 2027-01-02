/* a shared object linked against another, whose names the loader binds */
extern int  shared_add(int, int);
extern int  shared_table(int);
extern int *shared_base;

/* one address of the other one stored in data, one call, one read */
static int (*const stored)(int) = shared_table;

int
user_sum(void)
{
  int sum = shared_add(1, 1);

  sum += stored(0);
  return sum + *shared_base;
}
