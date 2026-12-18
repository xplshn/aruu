/* see LICENSE file for copyright and license details */
#include "../diskutil.h"
#include "../util.h"

#include <string.h>
#include <strings.h>

/* a source as the fstab writes it, LABEL=x or UUID=x or a path, and the type of the filesystem on a device: what mount and
 * fsck both ask before they act */

const char *
blockdev_resolve_source(const char *src, char *buf, size_t bufsz)
{
  struct BlockDevInfo *list, *cur;
  struct BlockDev      dev;
  char                 dev_type[32], dev_label[128], dev_uuid[128];
  const char          *target_val;
  int                  is_label;

  if (!src)
    return NULL;

  if (strncmp(src, "LABEL=", 6) == 0) {
    target_val = src + 6;
    is_label   = 1;
  } else if (strncmp(src, "UUID=", 5) == 0) {
    target_val = src + 5;
    is_label   = 0;
  } else {
    return src;
  }

  list = blockdev_get_list();
  if (!list)
    return NULL;

  /* the disks, and after each the partitions it holds: a filesystem is
   * mostly on a partition, and only a disc or an unpartitioned stick is a
   * whole disk */
  for (cur = list; cur; cur = cur->next) {
    struct BlockDevInfo *part;

    for (part = cur->parts; part; part = part->next) {
      if (blockdev_open(&dev, part->path, 0) != 0)
        continue;
      if (blockdev_detect_fs(
              &dev,
              dev_type,
              sizeof(dev_type),
              dev_label,
              sizeof(dev_label),
              dev_uuid,
              sizeof(dev_uuid)
          ) == 0
          && ((is_label && strcmp(dev_label, target_val) == 0)
              || (!is_label && strcasecmp(dev_uuid, target_val) == 0))) {
        blockdev_close(&dev);
        estrlcpy(buf, part->path, bufsz);
        blockdev_free_list(list);
        return buf;
      }
      blockdev_close(&dev);
    }
    if (blockdev_open(&dev, cur->path, 0) == 0) {
      if (blockdev_detect_fs(
              &dev,
              dev_type,
              sizeof(dev_type),
              dev_label,
              sizeof(dev_label),
              dev_uuid,
              sizeof(dev_uuid)
          )
          == 0) {
        if (is_label && strcmp(dev_label, target_val) == 0) {
          blockdev_close(&dev);
          estrlcpy(buf, cur->path, bufsz);
          blockdev_free_list(list);
          return buf;
        }
        if (!is_label && strcasecmp(dev_uuid, target_val) == 0) {
          blockdev_close(&dev);
          estrlcpy(buf, cur->path, bufsz);
          blockdev_free_list(list);
          return buf;
        }
      }
      blockdev_close(&dev);
    }
  }
  blockdev_free_list(list);
  return NULL;
}

const char *
blockdev_fs_type(const char *devpath, char *buf, size_t bufsz)
{
  struct BlockDev dev;
  char            label[128], uuid[128];

  if (!devpath)
    return NULL;
  if (blockdev_open(&dev, devpath, 0) == 0) {
    if (blockdev_detect_fs(&dev, buf, bufsz, label, sizeof(label), uuid, sizeof(uuid)) == 0) {
      blockdev_close(&dev);
      return buf;
    }
    blockdev_close(&dev);
  }
  return NULL;
}
