/* see license file for copyright and license details */
#include <stdbool.h>
#include "util.h"
#include "cc.h"

/* a system with no file of its own is taken for some unix */
const char ospredef[] = "#define __unix__ 1\n";
