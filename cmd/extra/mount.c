/* see LICENSE file for copyright and license details */

#include "source.h"

#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "diskutil.h"
#include "filesystem.h"
#include "fstab.h"
#include "loopdev.h"
#include "aruu_paths.h"
#include "text.h"
#include "util.h"
#include "wexec.h"

#define FSOPTS_MAXLEN 512

/* an option, the name that undoes it, and the flag it sets */
struct {
  const char *opt;
  const char *notopt;
  int         flag;
} optnames[] = {
    {"defaults", NULL, 0},
    {"remount", NULL, BLOCKDEV_REMOUNT},
    {"ro", "rw", BLOCKDEV_RDONLY},
    {"sync", "async", BLOCKDEV_SYNC},
    {"dirsync", NULL, BLOCKDEV_DIRSYNC},
    {"nodev", "dev", BLOCKDEV_NODEV},
    {"noatime", "atime", BLOCKDEV_NOATIME},
    {"noauto", "auto", 0},
    {"nofail", NULL, 0},
    {"nodiratime", "diratime", BLOCKDEV_NODIRATIME},
    {"noexec", "exec", BLOCKDEV_NOEXEC},
    {"nosuid", "suid", BLOCKDEV_NOSUID},
    {"mand", "nomand", BLOCKDEV_MANDLOCK},
    {"relatime", "norelatime", BLOCKDEV_RELATIME},
    {"bind", NULL, BLOCKDEV_BIND},
    {NULL, NULL, 0}
};

static int  argflags              = 0;
static int  flags                 = 0; /* what the options of this mount set */
static char fsopts[FSOPTS_MAXLEN] = "";
static char data[FSOPTS_MAXLEN]   = ""; /* the options the filesystem takes itself */
static int  nofail_opt            = 0;
static int  loop_opt              = 0;
static int  named                 = 0;  /* the flags the options name, set or cleared */
static char loop_dev[PATH_MAX]    = ""; /* loop=: the device asked for */

static char *
findtype(const char *types, const char *t)
{
  const char *p;
  size_t      len;

  for (len = strlen(t); (p = strstr(types, t)); types = p + len) {
    if (!strncmp(p, t, len) && (p[len] == '\0' || p[len] == ','))
      return (char *)p;
  }
  return NULL;
}

/* the flags of a mount that its table entry names: a remount or a bind sets them, and the table is
 * read back for them */
#define STATEFLAGS                                                                                 \
  (BLOCKDEV_RDONLY | BLOCKDEV_NOSUID | BLOCKDEV_NODEV | BLOCKDEV_NOEXEC | BLOCKDEV_NOATIME         \
   | BLOCKDEV_SYNC | BLOCKDEV_DIRSYNC | BLOCKDEV_NODIRATIME | BLOCKDEV_MANDLOCK                    \
   | BLOCKDEV_RELATIME)

/* the flag an option name sets (on is 1) or clears (on is 0). the name must be whole: a prefix of
 * one is no option. -1 when no name matches */
static int
optflag(const char *name, size_t len, int *on)
{
  size_t i;

  for (i = 0; optnames[i].opt; i++) {
    if (optnames[i].opt && strlen(optnames[i].opt) == len && !strncmp(name, optnames[i].opt, len)) {
      *on = 1;
      return optnames[i].flag;
    }
    if (optnames[i].notopt && strlen(optnames[i].notopt) == len
        && !strncmp(name, optnames[i].notopt, len)) {
      *on = 0;
      return optnames[i].flag;
    }
  }
  return -1;
}

/* the flags that the options of a mount table entry leave set */
static int
optstate(const char *opts)
{
  const char *name  = opts, *e;
  int         state = 0, on, f;

  do {
    e = strchr(name, ',');
    f = optflag(name, e ? (size_t)(e - name) : strlen(name), &on);
    if (f >= 0)
      state = on ? state | f : state & ~f;
    name = e ? e + 1 : NULL;
  } while (name);
  return state;
}

/* the options of popts into flags, and the ones no flag names into data */
static void
parseopts(const char *popts)
{
  unsigned int validopt;
  size_t       optlen, dlen = 0;
  const char  *name, *e;

  name    = popts;
  data[0] = '\0';
  do {
    if ((e = strstr(name, ",")))
      optlen = e - name;
    else
      optlen = strlen(name);

    validopt = 0;
    if (optlen == strlen(FSTAB_OPT_NOFAIL) && !strncmp(name, FSTAB_OPT_NOFAIL, optlen)) {
      nofail_opt = 1;
      validopt   = 1;
    }
    if (optlen >= 4 && !strncmp(name, "loop", 4) && (optlen == 4 || name[4] == '=')) {
      loop_opt = 1;
      validopt = 1;
      if (optlen > 5 && optlen - 5 < sizeof(loop_dev)) {
        memcpy(loop_dev, name + 5, optlen - 5);
        loop_dev[optlen - 5] = '\0';
      }
    }
    if (!validopt) {
      int on, f = optflag(name, optlen, &on);

      if (f >= 0) {
        validopt = 1;
        flags    = on ? flags | f : flags & ~f;
        named |= f;
      }
    }

    if (!validopt && optlen > 0) {
      /* unknown option, pass as data option to the filesystem */
      if (dlen + optlen + 2 >= sizeof(data))
        return; /* prevent overflow */
      if (dlen)
        data[dlen++] = ',';
      memcpy(&data[dlen], name, optlen);
      dlen += optlen;
      data[dlen] = '\0';
    }
    name = e + 1;
  } while (e);
}

/* the loop device is attached read-only when the mount asks for it, and the
 * descriptor stays open until the exit, which keeps the device for the mount */
static int
attach(const char *file, char *dev, size_t size)
{
  int readonly = (flags & BLOCKDEV_RDONLY) != 0, fd;

  fd = loopdev_attach(file, loop_dev[0] ? loop_dev : NULL, &readonly, dev, size);
  if (readonly)
    flags |= BLOCKDEV_RDONLY;
  return fd;
}

static int
mounthelper(const char *fsname, const char *dir, const char *fstype)
{
  pid_t       pid;
  char        eprog[PATH_MAX];
  char const *eargv[10];
  char       *found;
  int         status, i;

  if (!fstype || strcmp(fstype, FSTAB_TYPE_AUTO) == 0)
    return 1;

  snprintf(eprog, sizeof(eprog), "mount.%s", fstype);
  if (strcmp(argv0, eprog) == 0)
    return 1;

  /* no helper for this type: the backend mounts it, and nothing is printed. a mount.type of the box
   * is this program under another name, which is no helper either */
  if (wexec_is_builtin(eprog) || !(found = wwhich(eprog)))
    return 1;
  free(found);

  pid = fork();
  switch (pid) {
    case -1:
      weprintf("fork %s:", eprog);
      return -1;
    case 0:
      i          = 0;
      eargv[i++] = eprog;
      if (argflags & BLOCKDEV_BIND)
        eargv[i++] = "-B";
      if (argflags & BLOCKDEV_MOVE)
        eargv[i++] = "-M";
      if (argflags & BLOCKDEV_REC)
        eargv[i++] = "-R";

      if (fsopts[0]) {
        eargv[i++] = "-o";
        eargv[i++] = fsopts;
      }
      eargv[i++] = fsname;
      eargv[i++] = dir;
      eargv[i]   = NULL;

      wexecvp_self(eprog, (char *const *)eargv);
      break;
    default:
      if (waitpid(pid, &status, 0) < 0) {
        weprintf("waitpid:");
        return -1;
      }
      if (WIFEXITED(status))
        return WEXITSTATUS(status);
      else if (WIFSIGNALED(status))
        return 1;
      break;
  }
  return 0;
}

/* what is mounted now, read once: the entries the lookups hand out stay in it until the program
 * ends */
static struct FilesystemMount *cur;
static size_t                  ncur;

static void
load_mounts(void)
{
  if (!cur && fs_get_mounts(&cur, &ncur) < 0)
    weprintf("the mounts:");
}

/* what is mounted is read again, since a mount made by this program is not in the table read at the
 * start */
static void
reload_mounts(void)
{
  fs_free_mounts(cur, ncur);
  cur  = NULL;
  ncur = 0;
  load_mounts();
}

/* the flags the mount at dir has, as the table gives them: the last mount there when several are
 * stacked */
static int
mountedflags(const char *dir)
{
  int    state = 0;
  size_t i;

  reload_mounts();
  for (i = 0; i < ncur; i++)
    if (strcmp(cur[i].path, dir) == 0)
      state = optstate(cur[i].opts);
  return state;
}

/* the next entry of the fstab (fp), or of what is mounted now when fp is null, where *k says how
 * far that table has been read. the entry is a copy, and the caller frees it */
static int
next_entry(FILE *fp, size_t *k, struct FsTabEntry *e)
{
  if (fp)
    return fstab_next(fp, e);
  if (*k >= ncur)
    return 0;
  e->fsname = estrdup(cur[*k].source);
  e->type   = estrdup(cur[*k].type);
  e->dir    = estrdup(cur[*k].path);
  e->opts   = estrdup(cur[*k].opts);
  e->freq = e->passno = 0;
  (*k)++;
  return 1;
}

static int
mounted(const char *dir)
{
  struct stat st1, st2;
  size_t      i;

  if (stat(dir, &st1) < 0) {
    weprintf("stat %s:", dir);
    return 0;
  }
  load_mounts();
  for (i = 0; i < ncur; i++) {
    if (stat(cur[i].path, &st2) < 0) {
      weprintf("stat %s:", cur[i].path);
      continue;
    }
    if (st1.st_dev == st2.st_dev && st1.st_ino == st2.st_ino)
      return 1;
  }
  return 0;
}

/* an entry is the one asked for when it names the target, or the source when one is given */
static int
matches(const struct FsTabEntry *e, const char *source, const char *target)
{
  return strcmp(e->dir, target) == 0 || strcmp(e->fsname, target) == 0
         || (source && (strcmp(e->dir, source) == 0 || strcmp(e->fsname, source) == 0));
}

/* the entry for source or target, the first in what is mounted and then in the fstab. 1 when it is
 * found, and then e holds it, to be freed by the caller */
static int
lookup(const char *source, const char *target, struct FsTabEntry *e)
{
  FILE  *fp;
  size_t k;
  int    i, r = 0;

  load_mounts();
  for (i = 0; i < 2; i++) {
    fp = NULL;
    if (i == 1 && !(fp = fopen(ARUU_PATH_FSTAB, "r"))) {
      weprintf("open %s:", ARUU_PATH_FSTAB);
      continue;
    }
    k = 0;
    memset(e, 0, sizeof(*e));
    while ((r = next_entry(fp, &k, e)) == 1) {
      if (matches(e, source, target)) {
        if (fp)
          fclose(fp);
        return 1;
      }
      fstab_free(e);
    }
    if (r < 0)
      weprintf("%s:", i == 1 ? ARUU_PATH_FSTAB : "the mounts");
    if (fp)
      fclose(fp);
  }
  return 0;
}

/* the flags of the mount at dir that the options leave alone: what it has, apart from the ones
 * named */
static int
keptflags(int base)
{
  return ((base & ~named) | (flags & named)) & STATEFLAGS;
}

static int
blockcall(const char *dev, const char *dir, const char *type, int bits)
{
  if (blockdev_mount(dev, dir, type, bits, data) < 0) {
    weprintf("mount: %s:", dev);
    return 1;
  }
  return 0;
}

/* each flag the options name is in effect in the table now. one the kernel did not apply is said,
 * and fails */
static int
checkflags(const char *dir)
{
  int    now;
  size_t i;

  // the table is not there early in a boot, and nothing named leaves nothing to check in it
  if (!(named & STATEFLAGS))
    return 0;
  now = mountedflags(dir);
  for (i = 0; optnames[i].opt; i++) {
    int bit = optnames[i].flag;

    if (!(named & bit & STATEFLAGS) || ((now & bit) != 0) == ((flags & bit) != 0))
      continue;
    weprintf(
        "mount: %s: %s is not in effect\n",
        dir,
        (flags & bit) || !optnames[i].notopt ? optnames[i].opt : optnames[i].notopt
    );
    return 1;
  }
  return 0;
}

/* the mount is made with its flags, or a remount or a bind changes the flags it has to the ones
 * named. a remount keeps the others as the kernel gives them, and a bind is made and then changed,
 * since the kernel takes the flags of a bind only by a remount of it */
static int
mountflags(const char *dev, const char *dir, const char *type)
{
  int base;

  if (flags & BLOCKDEV_REMOUNT) {
    base = mountedflags(dir);
    if (blockcall(dev, dir, type, argflags | (flags & ~STATEFLAGS) | keptflags(base)))
      return 1;
  } else {
    if (blockcall(dev, dir, type, argflags | flags))
      return 1;
    if (flags & BLOCKDEV_BIND) {
      base = mountedflags(dir);
      if (((base ^ keptflags(base)) & STATEFLAGS) != 0
          && blockcall(dev, dir, type, BLOCKDEV_REMOUNT | BLOCKDEV_BIND | keptflags(base)))
        return 1;
    }
  }
  return checkflags(dir);
}

/* one mount: its source is resolved, a loop device attached for it when asked, its type found when
 * none is given, and then the helper or the backend does it. 0, or 1 where it fails and is said */
static int
mount_entry(const char *fsname, const char *dir, const char *type)
{
  char        resbuf[PATH_MAX], typebuf[32], dev[PATH_MAX];
  const char *realsrc, *det;
  int         r;

  realsrc = blockdev_resolve_source(fsname, resbuf, sizeof(resbuf));
  if (!realsrc) {
    if (nofail_opt)
      return 0;
    weprintf("mount: unable to resolve %s\n", fsname);
    return 1;
  }

  if (loop_opt && !(flags & (BLOCKDEV_REMOUNT | BLOCKDEV_BIND))) {
    /* the descriptor is left to the exit: until then it holds the device for the mount */
    if (attach(realsrc, dev, sizeof(dev)) < 0)
      return nofail_opt ? 0 : 1;
    realsrc = dev;
  }

  if (!type || strcmp(type, FSTAB_TYPE_AUTO) == 0) {
    det = blockdev_fs_type(realsrc, typebuf, sizeof(typebuf));
    if (det)
      type = det;
  }

  r = mounthelper(realsrc, dir, type);
  if (r == -1) {
    if (realsrc == dev)
      loopdev_release(dev);
    return 1;
  }
  if (r > 0 && mountflags(realsrc, dir, type)) {
    if (realsrc == dev)
      loopdev_release(dev);
    return nofail_opt ? 0 : 1;
  }
  return 0;
}

static int
mountall_one(const struct FsTabEntry *me, const char *types)
{
  /* has "noauto" option or already mounted: skip. swap has no
   * directory to mount on, swapon -a takes it */
  if (strcmp(me->type, FSTAB_TYPE_SWAP) == 0 || fstab_has(me->opts, FSTAB_OPT_NOAUTO)
      || mounted(me->dir))
    return 0;
  flags       = 0;
  fsopts[0]   = '\0';
  nofail_opt  = 0;
  loop_opt    = 0;
  loop_dev[0] = '\0';
  if (strlcat(fsopts, me->opts, sizeof(fsopts)) >= sizeof(fsopts)) {
    weprintf("%s: option string too long\n", me->dir);
    return 1;
  }
  parseopts(fsopts);
  /* if -t types specified:
   * if non-match, skip
   * if match and prefixed with "no", skip */
  if (types
      && ((types[0] == 'n' && types[1] == 'o' && findtype(types + 2, me->type))
          || (!findtype(types, me->type))))
    return 0;

  return mount_entry(me->fsname, me->dir, me->type);
}

static int
mountall(const char *types)
{
  struct FsTabEntry e;
  FILE             *fp;
  int               status = 0, r;

  if (!(fp = fopen(ARUU_PATH_FSTAB, "r")))
    eprintf("open %s:", ARUU_PATH_FSTAB);
  memset(&e, 0, sizeof(e));
  while ((r = fstab_next(fp, &e)) == 1) {
    status |= mountall_one(&e, types);
    fstab_free(&e);
  }
  if (r < 0) {
    weprintf("%s:", ARUU_PATH_FSTAB);
    status = 1;
  }
  fclose(fp);
  return status;
}

static void
usage(void)
{
  eprintf(
      "usage: %s [-BMRan] [-t fstype] [-o options] [source] "
      "[target]\n",
      argv0
  );
}

// ?man mount: mount a filesystem
// ?man arguments: source [target]
// ?man Mount a filesystem to the directory tree
// ?man A remount, and a bind with options, keeps the flags the mount has apart from the ones named. Each flag named is then read back from the mount table, and a flag not in effect fails the mount.
int
main(int argc, char *argv[])
{
  char             *types = NULL, *resolvpath = NULL;
  const char       *source, *target;
  struct FsTabEntry found;
  int               aflag = 0, status = 0;
  size_t            k;

  ARGBEGIN
  {
    // ?man -B: Bind a directory at a second place.
    case 'B':
      argflags |= BLOCKDEV_BIND;
      break;
    // ?man -M: Move a mounted tree to another place.
    case 'M':
      argflags |= BLOCKDEV_MOVE;
      break;
    // ?man -R: Operate recursively on directories.
    case 'R':
      argflags |= BLOCKDEV_REC;
      break;
    // ?man -a: Mount every file system of fstab which is not marked noauto.
    case 'a':
      aflag = 1;
      break;
    // ?man -o str: Mount options; loop or loop=dev mounts a file through a loop device.
    case 'o':
      estrlcat(fsopts, EARGF(usage()), sizeof(fsopts));
      parseopts(fsopts);
      break;
    // ?man -t types: Take only file systems of these types.
    case 't':
      types = EARGF(usage());
      break;
    // ?man -n: Accepted; no table of mounts is written here.
    case 'n':
      break;
    default:
      usage();
  }
  ARGEND;

  if (!types && strncmp(argv0, "mount.", 6) == 0)
    types = argv0 + 6;

  if (argc < 1 && aflag == 0) {
    load_mounts();
    for (k = 0; k < ncur; k++)
      printf("%s on %s type %s (%s)\n", cur[k].source, cur[k].path, cur[k].type, cur[k].opts);
    return 0;
  }

  if (aflag == 1)
    return mountall(types);

  source = argv[0];
  target = argv[1];

  if (!target) {
    target = argv[0];
    source = NULL;
    if (strcmp(target, "/") != 0) {
      if (!(resolvpath = realpath(target, NULL)))
        eprintf("realpath %s:", target);
      target = resolvpath;
    }
  }

  // a mount that says what, where and how has nothing to look up. a source such as tmpfs names no
  // one mount, and the options of another of that name are not this ones
  if ((!source || (!types && !((flags | argflags) & (BLOCKDEV_BIND | BLOCKDEV_MOVE))))
      && lookup(source, target, &found)) {
    if (!source) {
      target = found.dir;
      source = found.fsname;
    }
    if (!fsopts[0]) {
      estrlcat(fsopts, found.opts, sizeof(fsopts));
      parseopts(fsopts);
    }
    if (!types)
      types = found.type;
  } else {
    memset(&found, 0, sizeof(found));
  }
  if (!source)
    eprintf("can't find %s in /etc/fstab\n", target);

  status = mount_entry(source, target, types);
  fstab_free(&found);
  free(resolvpath);
  return status;
}
