/* see LICENSE file for copyright and license details */
/* a memory disk of the vnode kind shows a file as a device. nothing frees one at its last close, so
 * what mounts it says when it is done with it (loopdev_release), and the label tells the ones made
 * here from those a person made */
#include "../source.h"
#include "../aruu_paths.h"
#include "../filesystem.h"
#include "../loopdev.h"
#include "../util.h"

#include <sys/param.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/mdioctl.h>
#include <sys/stat.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LOOP_LABEL "mount-loop"

/* the unit of a memory disk named by path, -1 for another device */
static long
unit_of(const char *path)
{
  const char *p = path + sizeof(ARUU_FBSD_PATH_MD) - 1;
  char       *end;
  long        unit;

  if (strncmp(path, ARUU_FBSD_PATH_MD, sizeof(ARUU_FBSD_PATH_MD) - 1) || !*p)
    return -1;
  unit = strtol(p, &end, 10);
  return *end || unit < 0 ? -1 : unit;
}

int
loopdev_attach(const char *file, const char *want, int *readonly, char *dev, size_t size)
{
  struct md_ioctl mdio;
  struct stat     st;
  char            full[PATH_MAX], label[] = LOOP_LABEL;
  long            unit = -1;
  int             ctl, fd, ret = -1;

  if (want && (unit = unit_of(want)) < 0) {
    weprintf("%s: not a memory disk\n", want);
    return -1;
  }
  if (!realpath(file, full) || stat(full, &st) < 0) {
    weprintf("%s:", file);
    return -1;
  }
  /* the kernel opens the file itself, and would refuse to write one that cannot be written without
   * saying why */
  if (!*readonly) {
    if ((fd = open(full, O_RDWR)) >= 0)
      close(fd);
    else if (errno == EROFS || errno == EACCES || errno == EPERM)
      *readonly = 1;
  }
  if ((ctl = open(ARUU_FBSD_PATH_MDCTL, O_RDWR)) < 0) {
    weprintf("open %s:", ARUU_FBSD_PATH_MDCTL);
    return -1;
  }

  memset(&mdio, 0, sizeof(mdio));
  mdio.md_version   = MDIOVERSION;
  mdio.md_type      = MD_VNODE;
  mdio.md_file      = full;
  mdio.md_label     = label;
  mdio.md_mediasize = st.st_size;
  mdio.md_options   = MD_CLUSTER | (*readonly ? MD_READONLY : 0) | (want ? 0 : MD_AUTOUNIT);
  if (want)
    mdio.md_unit = unit;
  if (ioctl(ctl, MDIOCATTACH, &mdio) < 0) {
    weprintf("attaching %s:", file);
  } else {
    snprintf(dev, size, "%s%u", ARUU_FBSD_PATH_MD, mdio.md_unit);
    ret = 0;
  }
  close(ctl);
  return ret;
}

int
loopdev_release(const char *dev)
{
  struct md_ioctl mdio;
  char            file[PATH_MAX], label[PATH_MAX] = "";
  long            unit = unit_of(dev);
  int             ctl, ret = 0;

  if (unit < 0)
    return 0;
  if ((ctl = open(ARUU_FBSD_PATH_MDCTL, O_RDWR)) < 0) {
    weprintf("open %s:", ARUU_FBSD_PATH_MDCTL);
    return -1;
  }
  memset(&mdio, 0, sizeof(mdio));
  mdio.md_version = MDIOVERSION;
  mdio.md_unit    = unit;
  mdio.md_file    = file;
  mdio.md_label   = label;
  if (ioctl(ctl, MDIOCQUERY, &mdio) < 0) {
    weprintf("%s:", dev);
    ret = -1;
  } else if (strcmp(label, LOOP_LABEL) == 0) {
    /* a detach takes the unit alone, and refuses what the query filled in */
    memset(&mdio, 0, sizeof(mdio));
    mdio.md_version = MDIOVERSION;
    mdio.md_unit    = unit;
    if (ioctl(ctl, MDIOCDETACH, &mdio) < 0) {
      weprintf("detaching %s:", dev);
      ret = -1;
    }
  }
  close(ctl);
  return ret;
}

/* the last mount of that place or device is the one on top */
int
loopdev_behind(const char *target, char *dev, size_t size)
{
  struct FilesystemMount *mounts;
  char                   *path;
  size_t                  count, i;
  int                     found = 0;

  if (fs_get_mounts(&mounts, &count) < 0) {
    weprintf("the mounts:");
    return -1;
  }
  if (!(path = realpath(target, NULL)))
    path = estrdup(target);
  for (i = 0; i < count; i++)
    if (strcmp(mounts[i].path, path) == 0 || strcmp(mounts[i].source, path) == 0) {
      estrlcpy(dev, mounts[i].source, size);
      found = 1;
    }
  fs_free_mounts(mounts, count);
  free(path);
  return found;
}
