#ifndef ARUU_LOOPDEV_H
#define ARUU_LOOPDEV_H

#include <stddef.h>

/* a backend per kernel: a file made into a block device, so that a filesystem in a file can be
 * mounted. want names the device asked for, or is null for any free one. *readonly is set when the
 * file could only be opened for reading. dev gets the path of the device. the number returned is
 * not negative, and where it is a descriptor it holds the device until the mount does. -1, said on
 * stderr, when there is none to be had */
int loopdev_attach(const char *file, const char *want, int *readonly, char *dev, size_t size);

/* a device that nothing uses any longer: after a mount of it failed, or was taken down. a kernel
 * that frees it by itself does nothing, and so does one for a device that loopdev_attach did not
 * make. -1, said on stderr, when one it made cannot be freed */
int loopdev_release(const char *dev);

/* asked before an unmount: the device under the mount at target, or of that name, to release once
 * it is down. 1 with its path in dev, 0 where there is none to release, -1, said on stderr, when it
 * cannot be asked. a kernel that frees its own reads nothing and answers 0 */
int loopdev_behind(const char *target, char *dev, size_t size);

#endif
