/* a shared object whose names a program may take the place of */

int          listed = 1, kept = 2;
int          pair[2] = {8, 9};
int         *second  = &pair[1];
__thread int marked  = 3;
int          member(int);

__attribute__((visibility("hidden"))) int
inside(void)
{
  return 4;
}

int
offered(int v)
{
  return v + inside();
}

/* enough cases that the compiler jumps by a table */
int
reads(int n)
{
  switch (n) {
    case 0:
      return offered(listed);
    case 1:
      return offered(kept) * 3;
    case 2:
      return member(n) + 1;
    case 3:
      return *second + marked;
    case 4:
      return offered(n) - 2;
    case 5:
      return member(kept) * n;
    default:
      return offered(n);
  }
}
