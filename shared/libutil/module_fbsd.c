/* see LICENSE file for copyright and license details */
/* a module is a kld: the kernel finds one by name in its module folders, and loads what it needs
 * first */
#include "../source.h"
#include "../module.h"
#include "../util.h"

#include <sys/param.h>
#include <sys/types.h>
#include <sys/linker.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>

#define KLD_SUFFIX ".ko"

/* the settings of a module are variables of the kernel environment, set before it is loaded, not
 * words given to the load */
int
module_load(const char *file, const char *params)
{
  if (params) {
    errno = EINVAL;
    return -1;
  }
  return kldload(file) < 0 ? -1 : 0;
}

/* a loaded file is known by its name with the suffix */
int
module_unload(const char *name, int flags)
{
  char file[MAXPATHLEN];
  int  id;

  if (flags & ~MODULE_FORCE) {
    errno = EINVAL;
    return -1;
  }
  if (snprintf(file, sizeof(file), "%s%s", name, KLD_SUFFIX) >= (int)sizeof(file)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  if ((id = kldfind(file)) < 0)
    return -1;
  return kldunloadf(id, flags & MODULE_FORCE ? LINKER_UNLOAD_FORCE : LINKER_UNLOAD_NORMAL) < 0 ? -1
                                                                                               : 0;
}

int
module_each(void (*fn)(const struct Module *, void *), void *arg)
{
  struct kld_file_stat st;
  struct Module        m;
  int                  id;
  size_t               len;

  for (id = kldnext(0); id > 0; id = kldnext(id)) {
    st.version = sizeof(st);
    if (kldstat(id, &st) < 0)
      return -1;
    /* by the name rmmod takes, which is that of its file without the suffix */
    len = strlen(st.name);
    if (len >= sizeof(KLD_SUFFIX) && strcmp(st.name + len - strlen(KLD_SUFFIX), KLD_SUFFIX) == 0)
      st.name[len - strlen(KLD_SUFFIX)] = '\0';
    m.name  = st.name;
    m.size  = st.size;
    m.refs  = st.refs;
    m.users = "";
    fn(&m, arg);
  }
  return id < 0 ? -1 : 0;
}
