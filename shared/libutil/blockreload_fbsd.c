/* see LICENSE file for copyright and license details */
#include "../diskutil.h"
#include "../filesystem.h"

#include <string.h>

/* the kernel keeps what it read of a mounted filesystem, the superblock that
 * says it is not clean among it: an update with reload reads it again, which
 * only a mount that is read-only takes. the reload of ext2fs takes the boot
 * block for the superblock (ext2_reload of 15.1) and the next statfs panics,
 * so that one is left to a reboot */
int
blockdev_reload(const struct FilesystemMount *mount)
{
  if (!strcmp(mount->type, "ext2fs"))
    return 1;
  return blockdev_mount(
      mount->source, mount->path, mount->type, BLOCKDEV_REMOUNT | BLOCKDEV_RDONLY, "reload"
  );
}
