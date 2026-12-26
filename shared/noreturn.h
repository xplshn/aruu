/* see LICENSE file for copyright and license details */
#ifndef NORETURN_H
#define NORETURN_H

/* C99 has no way to say that a function does not return, and the build is
 * C99 (-std=c99 -pedantic refuses the C11 keyword and no compiler attribute
 * is used). under C11 and later the keyword is there, so the flow warnings
 * and the optimizer get the fact; a C99 build keeps the declarations and
 * loses it. */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define noreturn _Noreturn
#else
#define noreturn
#endif

#endif
