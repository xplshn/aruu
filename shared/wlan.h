/* see LICENSE file for copyright and license details */
#ifndef ARUU_WLAN_H
#define ARUU_WLAN_H

/* a backend per kernel: a wireless link named name made on the radio device, for a kernel where a
 * radio is not a link itself. 0, or -1 with errno: ENOTSUP where the radios driver makes its own
 * link */
int wlan_add(const char *name, const char *device);

#endif
