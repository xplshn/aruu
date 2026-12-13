/* asks the system for more than POSIX, which the build pins (-D_POSIX_C_SOURCE): a file that needs a name POSIX
 * leaves out (SIGWINCH, getloadavg, the types of sys/sysctl.h) includes this before every system header. the pin is
 * lifted, since a BSD shows only what the standard names while it is set, and each system reads the macro it has,
 * so none is named for a system here */
#ifndef ARUU_SOURCE_H
#define ARUU_SOURCE_H

#undef _POSIX_C_SOURCE
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _BSD_SOURCE
#define _BSD_SOURCE
#endif
#ifndef _NETBSD_SOURCE
#define _NETBSD_SOURCE
#endif

#endif
