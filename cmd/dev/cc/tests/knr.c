/* K&R function definitions (6.9.1p6): the parameters are named by an identifier list and typed by
 * the declarations after the declarator. the types are promoted as an argument is (6.9.1p7), so a
 * float is a double and a char is an int inside the body. */

int
     sum(a, b)
int  a;
long b;
{
  return a + (int)b;
}

static double
      half(x)
float x;
{
  return x / 2;
}

static int
     ischar(c)
char c;
{
  return c == 'x' ? 1 : 0;
}

static int
     first(s)
char s[];
{
  return s[0];
}

static int
noparams()
{
  return 7;
}

int
main(void)
{
  char buf[2];

  buf[0] = 'z';
  buf[1] = '\0';
  if (sum(2, 3L) != 5)
    return __LINE__;
  if (half(3.0f) != 1.5)
    return __LINE__;
  if (ischar('x') != 1)
    return __LINE__;
  if (first(buf) != 'z')
    return __LINE__;
  if (noparams() != 7)
    return __LINE__;
  return 0;
}
