/* see LICENSE file for copyright and license details */
#include "../diskutil.h"
#include "../filesystem.h"

/* the kernel keeps what it read of a mounted filesystem, the superblock that
 * says it is not clean among it: an update with reload reads it again, which
 * only a mount that is read-only takes. so no repair takes a reboot */
int
blockdev_reload(const struct FilesystemMount *mount)
{
  return blockdev_mount(
      mount->source, mount->path, mount->type, BLOCKDEV_REMOUNT | BLOCKDEV_RDONLY, "reload"
  );
}
