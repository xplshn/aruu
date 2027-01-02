/* see LICENSE file for copyright and license details */

#include <sys/types.h>

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util.h"

#define SWAP_MAGIC1       "SWAPSPACE2"
#define SWAP_MAGIC2       "SWAP-SPACE"
#define SWAP_MAGIC_LENGTH (10)
#define SWAP_LABEL_LENGTH (16)
#define SWAP_LABEL_OFFSET (1024 + 4 + 4 + 4 + 16)

static void
usage(void)
{
  eprintf("usage: %s [-L label] device\n", argv0);
}

// ?man swaplabel: print or change swap label
// ?man arguments: device
// ?man Display or modify the label and uuid of a swap device.
int
main(int argc, char *argv[])
{
  int     setlabel = 0;
  int     fd;
  ssize_t pagesize;
  char   *page, *magic, *field;
  char   *label;
  char   *device;

  ARGBEGIN
  {
    // ?man -L label: Give the swap area this label.
    case 'L':
      setlabel = 1;
      label    = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc < 1)
    usage();
  device = argv[0];

  fd = open(device, O_RDWR);
  if (fd < 0)
    eprintf("open %s:", device);

  /* the header is the first page, read and written whole: a raw disk takes whole sectors only */
  pagesize = sysconf(_SC_PAGESIZE);
  page     = emalloc(pagesize);
  if (pread(fd, page, pagesize, 0) != pagesize)
    eprintf("reading %s:", device);
  magic = page + pagesize - SWAP_MAGIC_LENGTH;
  if (memcmp(magic, SWAP_MAGIC1, SWAP_MAGIC_LENGTH)
      && memcmp(magic, SWAP_MAGIC2, SWAP_MAGIC_LENGTH))
    eprintf("%s: is not a swap partition\n", device);
  field = page + SWAP_LABEL_OFFSET;

  if (!setlabel) {
    if (field[SWAP_LABEL_LENGTH - 1] != '\0')
      eprintf("invalid label\n");
    printf("label: %s\n", field);
  } else {
    if (strlen(label) + 1 > SWAP_LABEL_LENGTH)
      eprintf("label too long\n");
    memset(field, 0, SWAP_LABEL_LENGTH);
    memcpy(field, label, strlen(label));
    if (pwrite(fd, page, pagesize, 0) != pagesize)
      eprintf("writing %s:", device);
  }
  free(page);

  fsync(fd);
  close(fd);
  return 0;
}
