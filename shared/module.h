/* see LICENSE file for copyright and license details */
#ifndef ARUU_MODULE_H
#define ARUU_MODULE_H

#include <stddef.h>

/* a backend per kernel: the modules of the running kernel. each is 0, or -1 with errno, and what
 * the kernel has no way to do is EINVAL with nothing done */
#define MODULE_FORCE 0x1 /* take it out even when it is in use */
#define MODULE_WAIT  0x2 /* wait until it is no longer used */

struct Module {
  const char *name;
  size_t      size;
  long        refs;
  const char
      *users; /* the modules that use it, apart by commas, "" where the kernel does not say */
};

/* file is a module of a kernel, or where the kernel finds modules by name, that name. params are
 * its settings, null for none */
int module_load(const char *file, const char *params);
int module_unload(const char *name, int flags);
/* fn for each module loaded */
int module_each(void (*fn)(const struct Module *, void *), void *arg);

#endif
