/* a shared object which nothing has to be relocated in: what it keeps is
 * reached from where its code is */
static int calls;

int
helper(int a)
{
	return a + ++calls;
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
