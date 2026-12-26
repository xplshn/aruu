/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../text.h"
#include "../aruu_paths.h"
#include "../module.h"
#include "../util.h"

#include <sys/stat.h>
#include <sys/syscall.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int
module_load(const char *file, const char *params)
{
  struct stat st;
  char       *buf = NULL;
  ssize_t     n   = 0, r = 0;
  int         fd, e, ret = -1;

  if ((fd = open(file, O_RDONLY)) < 0)
    return -1;
  if (fstat(fd, &st) == 0) {
    buf = emalloc(st.st_size);
    while (n < st.st_size && (r = read(fd, buf + n, st.st_size - n)) > 0)
      n += r;
    if (n == st.st_size)
      ret = syscall(SYS_init_module, buf, (unsigned long)n, params ? params : "") < 0 ? -1 : 0;
    else if (r == 0)
      errno = EIO;
  }
  e = errno;
  free(buf);
  close(fd);
  errno = e;
  return ret;
}

int
module_unload(const char *name, int flags)
{
  int f = flags & MODULE_WAIT ? 0 : O_NONBLOCK;

  if (flags & MODULE_FORCE)
    f |= O_TRUNC;
  return syscall(SYS_delete_module, name, f) < 0 ? -1 : 0;
}

int
module_each(void (*fn)(const struct Module *, void *), void *arg)
{
  struct Module m;
  FILE         *fp;
  char         *buf = NULL, *size, *refs, *users;
  size_t        cap = 0, len;
  int           ret = 0;

  if (!(fp = fopen(ARUU_LINUX_PATH_PROC_MODULES, "r")))
    return -1;
  while (agetline(&buf, &cap, fp) != -1) {
    m.name = strtok(buf, " ");
    size   = strtok(NULL, " ");
    refs   = strtok(NULL, " ");
    users  = strtok(NULL, " ");
    if (!m.name || !size || !refs || !users) {
      errno = EINVAL;
      ret   = -1;
      break;
    }
    /* a comma ends the list, and a dash stands for an empty one */
    len = strlen(users) - 1;
    if (users[len] == ',' || users[len] == '-')
      users[len] = '\0';
    m.size  = strtoul(size, NULL, 10);
    m.refs  = strtol(refs, NULL, 10);
    m.users = users;
    fn(&m, arg);
  }
  if (ferror(fp))
    ret = -1;
  free(buf);
  fclose(fp);
  return ret;
}
