/* see LICENSE file for copyright and license details */
#ifndef ARUU_SWAP_H
#define ARUU_SWAP_H

/* a backend per kernel: start and stop paging on a device. each is 0, or -1 with errno. a flag the
 * kernel has no way to honour is EINVAL and nothing is started */
#define SWAP_DISCARD 0x1
#define SWAP_PREFER  0x2

int swap_on(const char *path, int flags);
int swap_off(const char *path);

#endif
