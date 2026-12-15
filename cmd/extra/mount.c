/* see LICENSE file for copyright and license details */

#include "source.h"

#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mntent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "diskutil.h"
#include "filesystem.h"
#include "loopdev.h"
#include "paths.h"
#include "text.h"
#include "util.h"
#include "wexec.h"

#define FSOPTS_MAXLEN 512

struct {
  const char   *opt;
  const char   *notopt;
  unsigned long v;
} optnames[] = {
    {"defaults", NULL, 0},
    {"remount", NULL, MS_REMOUNT},
    {"ro", "rw", MS_RDONLY},
    {"sync", "async", MS_SYNCHRONOUS},
#ifdef MS_DIRSYNC
    {"dirsync", NULL, MS_DIRSYNC},
#endif
#ifdef MS_NODEV
    {"nodev", "dev", MS_NODEV},
#endif
    {"noatime", "atime", MS_NOATIME},
    {"noauto", "auto", 0},
    {"nofail", NULL, 0},
#ifdef MS_NODIRATIME
    {"nodiratime", "diratime", MS_NODIRATIME},
#endif
    {"noexec", "exec", MS_NOEXEC},
    {"nosuid", "suid", MS_NOSUID},
#ifdef MS_MANDLOCK
    {"mand", "nomand", MS_MANDLOCK},
#endif
#ifdef MS_RELATIME
    {"relatime", "norelatime", MS_RELATIME},
#endif
    {"bind", NULL, MS_BIND},
    {NULL, NULL, 0}
};

static unsigned long argflags              = 0;
static char          fsopts[FSOPTS_MAXLEN] = "";
static int           nofail_opt            = 0;
static int           loop_opt              = 0;
static char          loop_dev[PATH_MAX]    = ""; /* loop=: the device asked for */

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

static void
parseopts(const char *popts, unsigned long *flags, char *data, size_t datasiz)
{
  unsigned int i, validopt;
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
    if (optlen == 6 && !strncmp(name, "nofail", 6)) {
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
    for (i = 0; !validopt && optnames[i].opt; i++) {
      if (optnames[i].opt && !strncmp(name, optnames[i].opt, optlen)) {
        *flags |= optnames[i].v;
        validopt = 1;
        break;
      }
      if (optnames[i].notopt && !strncmp(name, optnames[i].notopt, optlen)) {
        *flags &= ~optnames[i].v;
        validopt = 1;
        break;
      }
    }

    if (!validopt && optlen > 0) {
      /* unknown option, pass as data option to mount() */
      if (dlen + optlen + 2 >= datasiz)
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

/* the flags are mount flags and the device is the kernel's business, so what the backend wants is said here */
static int
attach(const char *file, unsigned long *flags, char *dev, size_t size)
{
  int readonly = (*flags & MS_RDONLY) != 0, fd;

  fd = loopdev_attach(file, loop_dev[0] ? loop_dev : NULL, &readonly, dev, size);
  if (readonly)
    *flags |= MS_RDONLY;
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

  if (!fstype || strcmp(fstype, "auto") == 0)
    return 1;

  snprintf(eprog, sizeof(eprog), "mount.%s", fstype);
  if (strcmp(argv0, eprog) == 0)
    return 1;

  /* no helper for this type: mount(2) does it, and nothing is printed. a mount.type of the box is this
   * program under another name, which is no helper either */
  if (wexec_is_builtin(eprog) || !(found = wwhich(eprog)))
    return 1;
  free(found);

  pid = fork();
  switch (pid) {
    case -1:
      break;
    case 0:
      i          = 0;
      eargv[i++] = eprog;
      if (argflags & MS_BIND)
        eargv[i++] = "-B";
#ifdef MS_MOVE
      if (argflags & MS_MOVE)
        eargv[i++] = "-M";
#endif
#ifdef MS_REC
      if (argflags & MS_REC)
        eargv[i++] = "-R";
#endif

      if (fsopts[0]) {
        eargv[i++] = "-o";
        eargv[i++] = fsopts;
      }
      eargv[i++] = fsname;
      eargv[i++] = dir;
      eargv[i]   = NULL;

      wexecvp_self(eprog, (char *const *)eargv);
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

static const char *
resolve_source(const char *src, char *buf, size_t bufsz)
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

static const char *
detect_fstype(const char *devpath, char *buf, size_t bufsz)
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

/* what is mounted now, read once: the entries the lookups hand out stay in it until the program ends */
static struct FilesystemMount *cur;
static size_t                  ncur;

static void
load_mounts(void)
{
  if (!cur && fs_get_mounts(&cur, &ncur) < 0)
    weprintf("the mounts:");
}

/* the next mount as a line of the fstab is read, so that what is mounted and what is to be are looked at the same way.
 * fp is the fstab, or null for what is mounted now, and *i says where in that table it is */
static struct mntent *
nextent(FILE *fp, size_t *i)
{
  static struct mntent me;

  if (fp)
    return getmntent(fp);
  if (*i >= ncur)
    return NULL;
  me.mnt_fsname = cur[*i].source;
  me.mnt_type   = cur[*i].type;
  me.mnt_dir    = cur[*i].path;
  me.mnt_opts   = cur[*i].opts;
  me.mnt_freq   = me.mnt_passno = 0;
  (*i)++;
  return &me;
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
// ?man mount a filesystem to the directory tree
int
main(int argc, char *argv[])
{
  char          *types = NULL, data[FSOPTS_MAXLEN] = "", *resolvpath = NULL;
  const char    *source, *target;
  struct mntent *me    = NULL;
  int            aflag = 0, status = 0, i, r;
  unsigned long  flags = 0;
  FILE          *fp   = NULL;
  size_t         k;

  ARGBEGIN
  {
    // ?man -B: specify option flag
    case 'B':
      argflags |= MS_BIND;
      break;
#ifdef MS_MOVE
    // ?man -M: specify option flag
    case 'M':
      argflags |= MS_MOVE;
      break;
#endif
#ifdef MS_REC
    // ?man -R: operate recursively on directories
    case 'R':
      argflags |= MS_REC;
      break;
#endif
    // ?man -a: print or show all entries
    case 'a':
      aflag = 1;
      break;
    // ?man -o:str: mount options; loop or loop=dev mounts a file through a loop device
    case 'o':
      estrlcat(fsopts, EARGF(usage()), sizeof(fsopts));
      parseopts(fsopts, &flags, data, sizeof(data));
      break;
    // ?man -t:str: sort or specify timestamp
    case 't':
      types = EARGF(usage());
      break;
    // ?man -n: print line numbers or counts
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
    goto mountall;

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

  load_mounts();
  for (i = 0; i < 2; i++) {
    k  = 0;
    fp = NULL;
    if (i == 1 && !(fp = setmntent("/etc/fstab", "r"))) {
      weprintf("setmntent /etc/fstab:");
      continue;
    }
    while ((me = nextent(fp, &k))) {
      if (strcmp(me->mnt_dir, target) == 0 || strcmp(me->mnt_fsname, target) == 0
          || (source && strcmp(me->mnt_dir, source) == 0)
          || (source && strcmp(me->mnt_fsname, source) == 0)) {
        if (!source) {
          target = me->mnt_dir;
          source = me->mnt_fsname;
        }
        if (!fsopts[0]) {
          estrlcat(fsopts, me->mnt_opts, sizeof(fsopts));
          parseopts(fsopts, &flags, data, sizeof(data));
        }
        if (!types)
          types = me->mnt_type;
        goto mountsingle;
      }
    }
    if (fp)
      endmntent(fp);
    fp = NULL;
  }
  if (!source)
    eprintf("can't find %s in /etc/fstab\n", target);

mountsingle:
  {
    char        resbuf[PATH_MAX];
    char        typebuf[32];
    const char *realsrc;

    realsrc = resolve_source(source, resbuf, sizeof(resbuf));
    if (!realsrc) {
      if (nofail_opt) {
        if (fp)
          endmntent(fp);
        free(resolvpath);
        return 0;
      }
      eprintf("mount: unable to resolve %s\n", source);
    }
    source = realsrc;

    if (loop_opt && !(flags & (MS_REMOUNT | MS_BIND))) {
      static char dev[PATH_MAX];

      if (attach(source, &flags, dev, sizeof(dev)) < 0) {
        if (fp)
          endmntent(fp);
        free(resolvpath);
        return nofail_opt ? 0 : 1;
      }
      /* the descriptor is left to the exit: until then it holds the device for the mount */
      source = dev;
    }

    if (!types || strcmp(types, "auto") == 0) {
      const char *det = detect_fstype(source, typebuf, sizeof(typebuf));
      if (det)
        types = (char *)det;
    }

    r = mounthelper(source, target, types);
    if (r == -1)
      status = 1;
    if (r > 0 && mount(source, target, types, argflags | flags, data) < 0) {
      if (!nofail_opt) {
        weprintf("mount: %s:", source);
        status = 1;
      }
    }
    if (fp)
      endmntent(fp);
    free(resolvpath);
    return status;
  }

mountall:
  if (!(fp = setmntent("/etc/fstab", "r")))
    eprintf("setmntent %s:", "/etc/fstab");
  while ((me = getmntent(fp))) {
    char        resbuf[PATH_MAX];
    char        typebuf[32];
    const char *realsrc;
    const char *mtype = me->mnt_type;

    /* has "noauto" option or already mounted: skip. swap has no
     * directory to mount on, swapon -a takes it */
    if (!strcmp(me->mnt_type, MNTTYPE_SWAP) || hasmntopt(me, MNTOPT_NOAUTO) || mounted(me->mnt_dir))
      continue;
    flags      = 0;
    fsopts[0]  = '\0';
    nofail_opt  = 0;
    loop_opt    = 0;
    loop_dev[0] = '\0';
    if (strlcat(fsopts, me->mnt_opts, sizeof(fsopts)) >= sizeof(fsopts)) {
      weprintf("%s: option string too long\n", me->mnt_dir);
      status = 1;
      continue;
    }
    parseopts(fsopts, &flags, data, sizeof(data));
    /* if -t types specified:
     * if non-match, skip
     * if match and prefixed with "no", skip */
    if (types
        && ((types[0] == 'n' && types[1] == 'o' && findtype(types + 2, me->mnt_type))
            || (!findtype(types, me->mnt_type))))
      continue;

    realsrc = resolve_source(me->mnt_fsname, resbuf, sizeof(resbuf));
    if (!realsrc) {
      if (nofail_opt)
        continue;
      weprintf("mount: unable to resolve %s\n", me->mnt_fsname);
      status = 1;
      continue;
    }

    if (loop_opt && !(flags & (MS_REMOUNT | MS_BIND))) {
      static char dev[PATH_MAX];

      if (attach(realsrc, &flags, dev, sizeof(dev)) < 0) {
        if (!nofail_opt)
          status = 1;
        continue;
      }
      realsrc = dev;
    }

    if (!mtype || strcmp(mtype, "auto") == 0) {
      const char *det = detect_fstype(realsrc, typebuf, sizeof(typebuf));
      if (det)
        mtype = det;
    }

    r = mounthelper(realsrc, me->mnt_dir, mtype);
    if (r > 0 && mount(realsrc, me->mnt_dir, mtype, argflags | flags, data) < 0) {
      if (!nofail_opt) {
        weprintf("mount: %s:", realsrc);
        status = 1;
      }
    }
  }
  endmntent(fp);

  return status;
}
