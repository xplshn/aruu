#ifndef ARUU_KVAR_H
#define ARUU_KVAR_H

/* a backend per kernel: a variable of the kernel's tree, named by its dotted path
 * (kernel.hostname). 0, or -1 with errno */

/* its value as text, in memory that the caller frees */
int kvar_get(const char *name, char **value);
int kvar_set(const char *name, const char *value);

#endif
