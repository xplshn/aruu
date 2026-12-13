/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../diskutil.h"
#include "../util.h"

#include <unistd.h>

/* a tool that writes a disk gets the files and the disklabel, nothing else */
void
blockdev_confine(void)
{
  if (pledge("stdio rpath wpath disklabel", NULL) == -1)
    eprintf("pledge:");
}
