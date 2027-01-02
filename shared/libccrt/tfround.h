/* tfround.h: the rounding mode of the machine, as quad.h counts them. a file for each machine,
 * which is all that the arithmetic of a 128 bit type needs of it */
#pragma GCC visibility push(hidden)
int                    __quad_rounding(void);
#pragma GCC visibility pop
