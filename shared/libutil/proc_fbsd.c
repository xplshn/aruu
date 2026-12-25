/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../proc.h"
#include "../util.h"

#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/stat.h>

/* the kernel user.h is under freebsd/ where the libc has a header of that name (the fat libc does), and is sys/ on a system without the prefix */
#if defined __has_include
#if __has_include(<freebsd/sys/user.h>)
#include <freebsd/sys/user.h>
#else
#include <sys/user.h>
#endif
#else
#include <sys/user.h>
#endif

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* the kernel hands the process table out through sysctl, one record each */
static int
kern_proc(int what, pid_t pid, void *buf, size_t *size)
{
  int    mib[4] = { CTL_KERN, KERN_PROC, what, (int)pid };
  size_t n      = what == KERN_PROC_PROC ? 3 : 4;

  return sysctl(mib, (u_int)n, buf, size, NULL, 0);
}

static int
one(pid_t pid, struct kinfo_proc *k)
{
  size_t size = sizeof(*k);

  if (kern_proc(KERN_PROC_PID, pid, k, &size) < 0)
    return -1;
  if (size != sizeof(*k)) {
    errno = ESRCH;
    return -1;
  }
  return 0;
}

static char
state_letter(int stat)
{
  switch (stat) {
    case SRUN:
      return 'R';
    case SSTOP:
      return 'T';
    case SZOMB:
      return 'Z';
    case SLOCK:
    case SWAIT:
      return 'D';
    default:
      return 'S';
  }
}

static void
fill(struct procinfo *p, const struct kinfo_proc *k)
{
  memset(p, 0, sizeof *p);
  p->pid       = k->ki_pid;
  p->ppid      = k->ki_ppid;
  p->pgid      = k->ki_pgid;
  p->sid       = k->ki_sid;
  p->ruid      = k->ki_ruid;
  p->euid      = k->ki_uid;
  p->rgid      = k->ki_rgid;
  p->egid      = k->ki_groups[0];
  p->state     = state_letter(k->ki_stat);
  p->nice      = k->ki_nice - NZERO;
  p->priority  = k->ki_pri.pri_level;
  p->nthreads  = k->ki_numthreads;
  p->start     = k->ki_start.tv_sec;
  p->cpu       = (unsigned long)(k->ki_runtime / 1000000);
  p->vsize_kib = (unsigned long)(k->ki_size / 1024);
  p->rss_kib   = (long)(k->ki_rssize * (getpagesize() / 1024));
  /* a terminal is one device number here, shown by its name */
  if (k->ki_tdev != NODEV) {
    p->tty_major = major(k->ki_tdev);
    p->tty_minor = minor(k->ki_tdev);
  }
  strlcpy(p->comm, k->ki_comm, sizeof p->comm);
}

int
proc_info(pid_t pid, struct procinfo *p)
{
  struct kinfo_proc k;

  if (one(pid, &k) < 0)
    return -1;
  fill(p, &k);
  return 0;
}

int
proc_each(proc_fn *fn, void *arg)
{
  struct kinfo_proc *all = NULL;
  struct procinfo    p;
  size_t             size = 0, i;

  /* the table may grow between the two calls, which the second says */
  do {
    free(all);
    all = NULL;
    if (kern_proc(KERN_PROC_PROC, 0, NULL, &size) < 0)
      return -1;
    size += size / 8;
    all = emalloc(size);
  } while (kern_proc(KERN_PROC_PROC, 0, all, &size) < 0 && errno == ENOMEM);
  if (!all)
    return -1;
  for (i = 0; i < size / sizeof(*all); i++) {
    fill(&p, &all[i]);
    if (fn(&p, arg))
      break;
  }
  free(all);
  return 0;
}

int
parsecmdline(pid_t pid, char *buf, size_t siz)
{
  size_t n = siz > 0 ? siz - 1 : 0, i;

  if (kern_proc(KERN_PROC_ARGS, pid, buf, &n) < 0 || n == 0)
    return -1;
  /* nul between the words, and after the last */
  if (buf[n - 1] == '\0')
    n--;
  buf[n] = '\0';
  for (i = 0; i < n; i++)
    if (buf[i] == '\0')
      buf[i] = ' ';
  return 0;
}

int
parsestat(pid_t pid, struct procstat *ps)
{
  struct procinfo p;

  if (proc_info(pid, &p) < 0)
    return -1;
  memset(ps, 0, sizeof *ps);
  ps->pid         = p.pid;
  ps->ppid        = p.ppid;
  ps->pgrp        = p.pgid;
  ps->sid         = p.sid;
  ps->state       = (unsigned char)p.state;
  ps->nice        = p.nice;
  ps->priority    = p.priority;
  ps->num_threads = p.nthreads;
  strlcpy(ps->comm, p.comm, sizeof ps->comm);
  return 0;
}

int
parsestatus(pid_t pid, struct procstatus *pstatus)
{
  struct procinfo p;

  if (proc_info(pid, &p) < 0)
    return -1;
  pstatus->uid  = p.ruid;
  pstatus->euid = p.euid;
  pstatus->gid  = p.rgid;
  pstatus->egid = p.egid;
  return 0;
}

int
pidfile(const char *file)
{
  char *end;

  errno = 0;
  strtol(file, &end, 10);
  return *end == '\0' && errno == 0;
}

/* the working directory is a record of its own, which few ask for */
int
proc_cwd(pid_t pid, char *buf, size_t n)
{
  struct kinfo_file f;
  int               mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_CWD, (int)pid };
  size_t            size   = sizeof(f);

  if (sysctl(mib, 4, &f, &size, NULL, 0) < 0 || n == 0)
    return -1;
  strlcpy(buf, f.kf_path, n);
  return 0;
}

int
proc_args(pid_t pid, char *buf, size_t n)
{
  return parsecmdline(pid, buf, n);
}

void
proc_ttyname(unsigned major, unsigned minor, char *buf, size_t n)
{
  const char *name = NULL;

  if (major || minor)
    name = devname(makedev(major, minor), S_IFCHR);
  strlcpy(buf, name ? name : "?", n);
}

ssize_t
proc_selfexe(char *buf, size_t n)
{
  int    mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
  size_t size   = n;

  if (sysctl(mib, 4, buf, &size, NULL, 0) < 0 || size == 0)
    return -1;
  /* readlink style: the length, no nul counted */
  return (ssize_t)size - 1;
}
