/* see LICENSE file for copyright and license details */
/* a plan made on an image, checked, written, saved and read again:
 *   cc -D_GNU_SOURCE -Ishared shared/libdisk/plan_test.c shared/libdisk/plan.c
 * shared/libdisk/label.c \
 *      shared/libdisk/layout_linux.c shared/libdisk/gpt.c shared/libutil/diskutil.c
 *      shared/libutil/hexval.c shared/libutil/eprintf.c shared/libutil/ealloc.c \
 *      shared/libutil/strlcpy.c -o plan_test &&
 * ./plan_test */
#include "layout.h"
#include "plan.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "aruu_paths.h"
static int nlines;
static void
line(const char *l, void *a)
{
  (void)a;
  nlines++;
  puts(l);
}
int
main(void)
{
  char path[] = ARUU_PATH_TMP "/plan_test.XXXXXX";
  int  fd     = mkstemp(path);
  assert(fd >= 0 && ftruncate(fd, (off_t)1 << 40) == 0);
  close(fd);
  struct plan before, p;
  char        why[200];
  char       *argv[16];
  char        store[256];
  assert(plan_read_disk(&before, path) == 0 && before.label.kind == LABEL_NONE);
  /* a disk with no table makes a plan too, and it is read back */
  {
    FILE *empty = tmpfile();

    assert(plan_save(&before, empty) == 0);
    rewind(empty);
    assert(plan_load(&p, empty, why, sizeof why) == 0 && p.label.kind == LABEL_NONE);
    fclose(empty);
  }
  p = before;
  {
    struct BlockDev d;
    assert(blockdev_open(&d, path, 0) == 0);
    assert(label_init(&p.label, &d, LABEL_GPT) == 0);
    blockdev_close(&d);
  }
  assert(plan_check(&p, PLAN_NEED_ROOT, why, sizeof why) < 0);
  assert(plan_add(&p, 0, 2048, "ef02", "BIOS", "", "", "") == 0);
  assert(plan_add(&p, 0, 64 * 2048, "ef00", "ESP", "vfat", ARUU_PATH_ESP, "ESP") == 1);
  assert(plan_add(&p, 0, 0, "8300", "ROOT", "ext4", "/", "") == 2);
  assert(plan_check(&p, PLAN_NEED_ROOT | PLAN_NEED_BOOT, why, sizeof why) == 0);
  {
    uint64_t end        = p.label.part[2].end;
    p.label.part[2].end = p.label.part[2].start + 2047;
    assert(plan_check(&p, 0, why, sizeof why) < 0);
    p.label.part[2].end = end;
  }
  assert(plan_changes(&before, &p, line, NULL) >= 3);
  char target[PLAN_PATH + 8];
  plan_part_path(p.disk, 2, target, sizeof target);
  assert(
      plan_mkfs_argv(&p, 2, argv, 16, store, sizeof store) == 0 && !strcmp(argv[0], "mkfs.ext4")
      && !strcmp(argv[1], target) && !argv[2]
  );
  assert(plan_write_table(&p) == 0);
  FILE *f = tmpfile();
  assert(plan_save(&p, f) == 0);
  rewind(f);
  struct plan q;
  assert(plan_load(&q, f, why, sizeof why) == 0);
  for (int i = 0; i < 3; i++) {
    assert(
        q.label.part[i].start == p.label.part[i].start && q.label.part[i].end == p.label.part[i].end
    );
    assert(!strcmp(q.attr[i].fs, p.attr[i].fs) && !strcmp(q.attr[i].mount, p.attr[i].mount));
  }
  struct plan r;
  assert(plan_read_disk(&r, path) == 0 && r.label.kind == LABEL_GPT && r.label.part[2].used);
  p.attr[1].mount[0] = 'x';
  assert(plan_check(&p, 0, why, sizeof why) < 0);
  puts(why);
  plan_set(&p, 1, "vfat", "/", NULL, 1);
  assert(plan_check(&p, 0, why, sizeof why) < 0);
  puts(why);
  {
    struct plan g;
    char        dev[64];
    int         order[8];
    assert(plan_guided(&g, path, 128, "ext4") == 0);
    assert(plan_role(&g, "esp", dev, sizeof dev) == 1 && g.label.part[1].used);
    assert(plan_role(&g, "bios", dev, sizeof dev) == 1 && !strcmp(dev, "1"));
    assert(plan_role(&g, "rootfs", dev, sizeof dev) == 1 && !strcmp(dev, "ext4"));
    assert(
        plan_mount_order(&g, order, 8) == 2 && !strcmp(g.attr[order[0]].mount, "/")
        && !strcmp(g.attr[order[1]].mount, ARUU_PATH_ESP)
    );
    assert(plan_check(&g, PLAN_NEED_ROOT | PLAN_NEED_BOOT, why, sizeof why) == 0);
  }
  /* each filesystem the kernel starts from makes a layout, its root of the type the loader knows */
  {
    int                   n;
    const struct plan_fs *f = plan_filesystems(&n);

    for (int i = 0; i < n; i++) {
      struct plan g;

      if (!f[i].bootable)
        continue;
      assert(plan_guided(&g, path, 0, f[i].name) == 0);
      assert(!strcmp(g.label.part[2].type, layout_type_of(f[i].name)));
    }
  }
  unlink(path);
  puts("plan_test: ok");
  return 0;
}
