/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../kvar.h"
#include "../aruu_paths.h"
#include "../text.h"
#include "../util.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* the tree is a directory: the dots of the name are its slashes. a name that climbs out of it is
 * refused */
static int
var_path(const char *name, char *path, size_t size)
{
  size_t i;

  if (strstr(name, "..") || strlcpy(path, ARUU_LINUX_PATH_PROC_SYS "/", size) >= size
      || strlcat(path, name, size) >= size) {
    errno = EINVAL;
    return -1;
  }
  for (i = strlen(ARUU_LINUX_PATH_PROC_SYS "/"); path[i]; i++)
    if (path[i] == '.')
      path[i] = '/';
  return 0;
}

int
kvar_get(const char *name, char **value)
{
  char    path[PATH_MAX];
  char   *buf = NULL, *tmp, *nl;
  size_t  i = 0, size = 1;
  ssize_t n;
  char    c;
  int     fd;

  if (var_path(name, path, sizeof(path)) < 0 || (fd = open(path, O_RDONLY)) < 0)
    return -1;
  for (;;) {
    n = read(fd, &c, 1);
    if (n < 0) {
      close(fd);
      free(buf);
      return -1;
    }
    if (n == 0)
      break;
    if (i == size - 1) {
      size *= 2;
      tmp = erealloc(buf, size);
      buf = tmp;
    }
    buf[i++] = c;
  }
  close(fd);
  if (!buf)
    buf = estrdup("");
  buf[i] = '\0';
  if ((nl = strrchr(buf, '\n')))
    *nl = '\0';
  *value = buf;
  return 0;
}

int
kvar_set(const char *name, const char *value)
{
  char    path[PATH_MAX];
  ssize_t n;
  int     fd, e;

  if (var_path(name, path, sizeof(path)) < 0 || (fd = open(path, O_WRONLY)) < 0)
    return -1;
  n = write(fd, value, strlen(value));
  e = errno;
  close(fd);
  if ((size_t)n != strlen(value)) {
    errno = n < 0 ? e : EIO;
    return -1;
  }
  return 0;
}
