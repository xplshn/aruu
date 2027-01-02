/* code written at run time, run after __builtin___clear_cache. linked so that its data may run */
extern const unsigned int answer[2];
static unsigned int       code[2];

int
main(void)
{
  int (*volatile f)(void) = (int (*)(void))(void *)code;

  code[0] = answer[0];
  code[1] = answer[1];
  __builtin___clear_cache((char *)code, (char *)(code + 2));
  return f() != 42;
}
