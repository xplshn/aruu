/* the guest of the kernel test: an init that mounts /dev/vda as ext4 on /m and loads it with random
 * work until the host stops the machine, or (mode=verify) reads the whole tree, writes, unmounts
 * and powers off. Every line it says on the console starts with "@ ": CHG and CHGD before a path is
 * changed, SYNC after an fsync returned for it (name, size, crc32 of the content), so a SYNC
 * without a later CHG is a promise the disk has to keep */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

#define NSPARSE 8
static uint64_t rs;
static uint32_t crctab[256];
static char     blob[3][3000];
static int      held[4] = {-1, -1, -1, -1};
static char     recent[16][200];
static unsigned nrecent;

static void
remember(const char *p)
{
  snprintf(recent[nrecent++ % 16], 200, "%s", p);
}

static uint32_t
rnd(void)
{
  rs ^= rs << 13;
  rs ^= rs >> 7;
  rs ^= rs << 17;
  return rs >> 11;
}

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void
say(const char *fmt, ...)
{
  char    b[600];
  va_list ap;
  int     n;

  n = snprintf(b, sizeof b, "@ ");
  va_start(ap, fmt);
  n += vsnprintf(b + n, sizeof b - n, fmt, ap);
  va_end(ap);
  b[n++] = '\n';
  write(1, b, n);
}

/* the crc of cksum(1): the bytes, then the length, least significant byte first */
static uint32_t
crc(uint32_t c, const unsigned char *p, size_t n)
{
  while (n--)
    c = (c << 8) ^ crctab[(c >> 24) ^ *p++];
  return c;
}

static uint32_t
cksum(uint32_t c, uint64_t len)
{
  unsigned char b[8];
  int           n = 0;

  for (; len; len >>= 8)
    b[n++] = len;
  return ~crc(c, b, n);
}

static void
path(char *b, size_t n)
{
  int d = rnd() % 3, s = rnd() % 4;

  if (s == 0)
    snprintf(b, n, "/m/D%d/F%u", d, rnd() % 12);
  else
    snprintf(b, n, "/m/D%d/S%d/F%u", d, s, rnd() % 12);
}

static void
parents(const char *p)
{
  char b[200], *s;

  snprintf(b, sizeof b, "%s", p);
  for (s = b + 3; (s = strchr(s, '/')); *s++ = '/') {
    *s = 0;
    mkdir(b, 0755);
  }
}

static void
fill(unsigned char *b, size_t n)
{
  size_t i;

  for (i = 0; i < n; i++)
    b[i] = rnd();
}

/* the crc of a whole file as read back, holes as zeros */
static int
sumfd(int fd, off_t *size, uint32_t *sum)
{
  static unsigned char b[65536];
  struct stat          st;
  off_t                at = 0;
  ssize_t              n;

  if (fstat(fd, &st) < 0)
    return -1;
  *sum = 0;
  while ((n = pread(fd, b, sizeof b, at)) > 0) {
    *sum = crc(*sum, b, n);
    at += n;
  }
  *size = st.st_size;
  *sum  = cksum(*sum, st.st_size);
  return n < 0 || at != st.st_size ? -1 : 0;
}

static void
syncdir(const char *p)
{
  char b[200];
  int  fd;

  snprintf(b, sizeof b, "%s", p);
  *strrchr(b, '/') = 0;
  if ((fd = open(b, O_RDONLY | O_DIRECTORY)) >= 0) {
    fsync(fd);
    close(fd);
  }
}

static void
dosync(const char *p)
{
  uint32_t sum;
  off_t    size;
  int      fd = open(p, O_RDONLY);

  if (fd < 0)
    return;
  if (fsync(fd) == 0 && sumfd(fd, &size, &sum) == 0) {
    syncdir(p);
    say("SYNC %s %lld %u", p, (long long)size, sum);
  }
  close(fd);
}

static void
rmtree(const char *p)
{
  DIR           *d = opendir(p);
  struct dirent *e;
  char           b[300];

  if (!d) {
    unlink(p);
    return;
  }
  while ((e = readdir(d)))
    if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
      snprintf(b, sizeof b, "%s/%s", p, e->d_name);
      rmtree(b);
    }
  closedir(d);
  rmdir(p);
}

static void
op(void)
{
  char          p[200], q[200], name[32];
  unsigned char buf[40000];
  size_t        n;
  int           fd, k = rnd() % 100, i;
  off_t         at;

  path(p, sizeof p);
  if (k < 14) {
    say("OP create %s", p);
    parents(p);
    say("CHG %s", p);
    remember(p);
    if ((fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
      n = rnd() % 3 ? rnd() % 9000 : rnd() % 40000;
      fill(buf, n);
      if (write(fd, buf, n) < 0)
        say("ERR write %d", errno);
      close(fd);
    } else
      say("ERR open %d", errno);
  } else if (k < 24) {
    if (nrecent)
      snprintf(p, sizeof p, "%s", recent[rnd() % (nrecent < 16 ? nrecent : 16)]);
    say("OP append %s", p);
    say("CHG %s", p);
    if ((fd = open(p, O_WRONLY | O_APPEND)) >= 0) {
      n = rnd() % 12000;
      fill(buf, n);
      if (write(fd, buf, n) < 0)
        say("ERR write %d", errno);
      close(fd);
    }
  } else if (k < 32) {
    say("OP truncate %s", p);
    say("CHG %s", p);
    at = rnd() % 4 ? rnd() % 30000 : (off_t)(rnd() % 80) << 20;
    if (truncate(p, at) < 0)
      say("ERR truncate %d", errno);
  } else if (k < 38) {
    static const off_t where[NSPARSE] = {
        0, 49152, 53248, 4194304, 4198400, 5000000, 20971520, 8388608
    };
    say("OP sparse %s", p);
    parents(p);
    say("CHG %s", p);
    remember(p);
    if ((fd = open(p, O_WRONLY | O_CREAT, 0644)) >= 0) {
      for (i = rnd() % 3 + 1; i > 0; i--) {
        n = rnd() % 9000;
        fill(buf, n);
        if (pwrite(fd, buf, n, where[rnd() % NSPARSE]) < 0)
          say("ERR pwrite %d", errno);
      }
      close(fd);
    }
  } else if (k < 46) {
    say("OP rename %s", p);
    path(q, sizeof q);
    parents(q);
    say("CHG %s", p);
    say("CHG %s", q);
    if (rename(p, q) < 0)
      say("ERR rename %d", errno);
  } else if (k < 50) {
    say("OP link %s", p);
    snprintf(q, sizeof q, "/m/L/N%u", rnd() % 30);
    mkdir("/m/L", 0755);
    unlink(q);
    if (link(p, q) < 0)
      say("ERR link %d", errno);
  } else if (k < 56) {
    say("OP unlink %s", p);
    say("CHG %s", p);
    if (unlink(p) < 0)
      say("ERR unlink %d", errno);
  } else if (k < 60) {
    snprintf(q, sizeof q, "/m/T%u", rnd() % 6);
    say("OP tree %s", q);
    say("CHGD %s", q);
    mkdir(q, 0755);
    for (i = rnd() % 4 + 1; i > 0; i--) {
      snprintf(p, sizeof p, "%s/a%u", q, rnd() % 4);
      mkdir(p, 0755);
      snprintf(p + strlen(p), sizeof p - strlen(p), "/b%u", rnd() % 3);
      mkdir(p, 0755);
      snprintf(p + strlen(p), sizeof p - strlen(p), "/f%u", rnd() % 5);
      if ((fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
        n = rnd() % 5000;
        fill(buf, n);
        if (write(fd, buf, n) < 0)
          say("ERR write %d", errno);
        close(fd);
      }
    }
  } else if (k < 63) {
    snprintf(q, sizeof q, "/m/T%u", rnd() % 6);
    say("OP rmtree %s", q);
    say("CHGD %s", q);
    rmtree(q);
  } else if (k < 65) {
    snprintf(q, sizeof q, "/m/T%u", rnd() % 6);
    snprintf(p, sizeof p, "/m/D%u/T%u", rnd() % 4, rnd() % 6);
    say("OP renamedir %s", q);
    say("CHGD %s", q);
    say("CHGD %s", p);
    if (rename(q, p) < 0)
      say("ERR renamedir %d", errno);
  } else if (k < 69) {
    say("OP bigdir");
    say("CHGD /m/B");
    mkdir("/m/B", 0755);
    for (i = rnd() % 60; i >= 0; i--) {
      snprintf(q, sizeof q, "/m/B/%0100u", rnd() % 90);
      if (rnd() % 3 == 0)
        unlink(q);
      else if ((fd = open(q, O_WRONLY | O_CREAT, 0644)) >= 0)
        close(fd);
    }
  } else if (k < 75) {
    i = rnd() % 4;
    say("OP orphan %s slot %d", p, i);
    if (held[i] >= 0) {
      close(held[i]);
      held[i] = -1;
    }
    parents(p);
    say("CHG %s", p);
    if ((fd = open(p, O_RDWR | O_CREAT | O_TRUNC, 0644)) >= 0) {
      n = rnd() % 30000;
      fill(buf, n);
      if (write(fd, buf, n) < 0)
        say("ERR write %d", errno);
      if (unlink(p) < 0)
        say("ERR unlink %d", errno);
      held[i] = fd;
    }
  } else if (k < 78) {
    i = rnd() % 4;
    say("OP orphanwrite slot %d", i);
    if (held[i] >= 0) {
      n = rnd() % 9000;
      fill(buf, n);
      if (rnd() % 2)
        ftruncate(held[i], rnd() % 20000);
      else if (pwrite(held[i], buf, n, rnd() % 50000) < 0)
        say("ERR pwrite %d", errno);
    }
  } else if (k < 85) {
    snprintf(name, sizeof name, "user.k%u", rnd() % 6);
    say("OP setxattr %s %s", p, name);
    say("CHG %s", p);
    i = rnd() % 5;
    if (i < 2) {
      snprintf((char *)buf, sizeof buf, "v%u", rnd() % 50);
      n = strlen((char *)buf);
    } else {
      n = 500 + (i - 2) * 1000;
      memcpy(buf, blob[i - 2], n);
    }
    if (lsetxattr(p, name, buf, n, 0) < 0)
      say("ERR setxattr %d", errno);
  } else if (k < 88) {
    snprintf(name, sizeof name, "user.k%u", rnd() % 6);
    say("OP rmxattr %s %s", p, name);
    say("CHG %s", p);
    lremovexattr(p, name);
  } else {
    if (nrecent)
      snprintf(p, sizeof p, "%s", recent[rnd() % (nrecent < 16 ? nrecent : 16)]);
    say("OP fsync %s", p);
    dosync(p);
  }
}

static void
readtree(const char *p)
{
  static unsigned char b[65536];
  DIR                 *d = opendir(p);
  struct dirent       *e;
  char                 q[300];
  int                  fd;

  if (d) {
    while ((e = readdir(d)))
      if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) {
        snprintf(q, sizeof q, "%s/%s", p, e->d_name);
        readtree(q);
      }
    closedir(d);
    return;
  }
  if ((fd = open(p, O_RDONLY)) >= 0) {
    while (read(fd, b, sizeof b) > 0)
      ;
    close(fd);
  }
}

int
main(void)
{
  char     cmd[400], line[300], *s;
  uint32_t i, j, c;
  int      fd, verify, bad = 0;
  long     seed = 1;
  ssize_t  n;

  mkdir("/proc", 0755);
  mkdir("/dev", 0755);
  mount("proc", "/proc", "proc", 0, "");
  mount("devtmpfs", "/dev", "devtmpfs", 0, "");
  for (i = 0; i < 256; i++) {
    for (c = i << 24, j = 0; j < 8; j++)
      c = c & 0x80000000 ? (c << 1) ^ 0x04c11db7 : c << 1;
    crctab[i] = c;
  }
  if ((fd = open("/proc/cmdline", O_RDONLY)) >= 0) {
    n                  = read(fd, cmd, sizeof cmd - 1);
    cmd[n > 0 ? n : 0] = 0;
    close(fd);
  } else
    cmd[0] = 0;
  if ((s = strstr(cmd, "seed=")))
    seed = atol(s + 5);
  verify = strstr(cmd, "mode=verify") != NULL;
  rs     = seed * 2654435761u + 88172645463325252ull;
  for (i = 0; i < 20; i++)
    rnd();
  for (i = 0; i < 3; i++)
    fill((unsigned char *)blob[i], sizeof blob[i]);
  mkdir("/m", 0755);
  s = strstr(cmd, "opts=");
  snprintf(line, sizeof line, "%s", s ? s + 5 : "");
  if ((s = strpbrk(line, " \n")))
    *s = 0;
  if (mount("/dev/vda", "/m", "ext4", 0, line) < 0) {
    say("MOUNTFAIL %d", errno);
    reboot(RB_POWER_OFF);
  }
  say("MOUNTED opts=%s seed=%ld cmd=%s", line, seed, cmd);
  if (verify) {
    readtree("/m");
    for (i = 0; i < 400; i++)
      op();
    readtree("/m");
    for (i = 0; i < 4; i++)
      if (held[i] >= 0)
        close(held[i]);
    sync();
    if (umount("/m") < 0)
      say("UMOUNTFAIL %d", errno);
    if ((fd = open("/dev/kmsg", O_RDONLY | O_NONBLOCK)) >= 0) {
      while ((n = read(fd, line, sizeof line - 1)) > 0) {
        line[n] = 0;
        if (strstr(line, "EXT4-fs error") || strstr(line, "EXT4-fs warning") || strstr(line, "JBD2")
            || strstr(line, "corrupt")) {
          say("DMESG %s", line);
          bad++;
        }
      }
      close(fd);
    }
    say("VERIFIED %d", bad);
    sync();
    reboot(RB_POWER_OFF);
  }
  for (;;) {
    op();
    usleep(1500);
  }
}
