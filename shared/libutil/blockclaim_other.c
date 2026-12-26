/* see LICENSE file for copyright and license details */
#include "../diskutil.h"

/* no claim on a device by open(2) here, and no loop devices to ask */
int
blockdev_claim_flags(void)
{
  return 0;
}

int
blockdev_check_flags(const char *dev)
{
  (void)dev;
  return 0;
}

void
blockdev_check_loop(const struct stat *target, const char *name)
{
  (void)target;
  (void)name;
}
