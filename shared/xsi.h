/* source.h plus the xsi names that a libc shows only on request (strptime, nftw). 700 is the newest
 * level and hides nothing a BSD shows by default for the files that include this, which need no
 * BSD-only name */
#ifndef ARUU_XSI_H
#define ARUU_XSI_H

#include "source.h"

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif

#endif
