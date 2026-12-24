/* see LICENSE file for copyright and license details */
#ifndef NORETURN_H
#define NORETURN_H

/* C99 has no way to say that a function does not return, and the build is
 * C99 (-std=c99 -pedantic refuses the C11 keyword and no compiler attribute
 * is used). the declarations keep their place; only the flow warnings
 * and the optimizer lose the fact. */
#define noreturn

#endif
