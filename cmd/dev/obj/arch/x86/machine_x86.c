/* see LICENSE file for copyright and license details */

#include "../../../elffmt.h"
#include "../../machine.h"
#include "util.h"

static const char *const relocs[] = {
#define R(name, number) [number] = #name,
#include "relocs.def"
#undef R
};

const struct Machine machine_x86 = {EM_386, "386", relocs, LEN(relocs), 0};
