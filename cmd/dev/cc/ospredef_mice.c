/* see license file for copyright and license details */
#include <stdbool.h>
#include "util.h"
#include "cc.h"

/* a program of the mice target is told no kernel, since one file runs on each */
const char ospredef[] = "#define __MICE__ 1\n";
