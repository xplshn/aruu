/* see LICENSE file for copyright and license details */
#include "../diskutil.h"

/* no reload is asked of this kernel: it keeps what it read of a mounted
 * filesystem, inodes among it, and writing over them would undo a repair */
int
blockdev_reload(const struct FilesystemMount *mount)
{
  (void)mount;
  return 1;
}
