/* see LICENSE file for copyright and license details */
#ifndef ARUU_MODNAME_H
#define ARUU_MODNAME_H

/* the name of the module at path: without its folders and suffixes, a dash read as an underscore.
 * dst has MODULE_NAME_MAX bytes */
#define MODULE_NAME_MAX 256
void module_name(char *dst, const char *path);

#endif
