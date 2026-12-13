#ifndef ARUU_LOOPDEV_H
#define ARUU_LOOPDEV_H

#include <stddef.h>

/* a backend per kernel: a file made into a block device, so that a filesystem in a file can be mounted. want names the
 * device asked for, or is null for any free one. *readonly is set when the file could only be opened for reading. dev
 * gets the path of the device. the device is freed when its last use ends, so a mount that fails, or the umount, leaves
 * none behind. the descriptor returned holds it until the mount does. -1, said on stderr, when there is none to be had */
int loopdev_attach(const char *file, const char *want, int *readonly, char *dev, size_t size);

#endif
