/* see LICENSE file for copyright and license details */
#include "../accounts.h"
#include "../aruu_paths.h"
#include "accounts_file.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define NAME_MAX_ACCT 32

int
acct_valid_name(const char *name)
{
  size_t n = strlen(name);

  if (n == 0 || n > NAME_MAX_ACCT || !(islower((unsigned char)name[0]) || name[0] == '_'))
    return 0;
  for (; *name; name++)
    if (!islower((unsigned char)*name) && !isdigit((unsigned char)*name) && *name != '_'
        && *name != '-')
      return 0;
  return 1;
}

/* path written again through a file beside it, renamed over it: each line
 * put through fn (kept when fn is NULL), add appended when not NULL. the
 * file keeps its mode and owner */
int
acct_rewrite(const char *path, edit_fn *fn, void *arg, const char *add)
{
  char        tmp[PATH_MAX], line[LINE_MAX_ACCT], buf[LINE_MAX_ACCT];
  const char *r;
  struct stat st;
  FILE       *in, *out;
  int         fd, ok = 1;

  if (!(in = fopen(path, "r")))
    return -1;
  if (fstat(fileno(in), &st) < 0
      || snprintf(tmp, sizeof(tmp), "%s.acct", path) >= (int)sizeof(tmp)) {
    fclose(in);
    return -1;
  }
  unlink(tmp);
  if ((fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, st.st_mode & 07777)) < 0) {
    fclose(in);
    return -1;
  }
  /* the umask took bits off; root keeps the owner, anyone else cannot */
  fchmod(fd, st.st_mode & 07777);
  if (fchown(fd, st.st_uid, st.st_gid) < 0 && geteuid() == 0)
    ok = 0;
  if (!(out = fdopen(fd, "w"))) {
    close(fd);
    unlink(tmp);
    fclose(in);
    return -1;
  }
  while (ok && fgets(line, sizeof(line), in)) {
    line[strcspn(line, "\n")] = '\0';
    r                         = fn ? fn(line, buf, sizeof(buf), arg) : line;
    if (r && fprintf(out, "%s\n", r) < 0)
      ok = 0;
  }
  if (ok && add && fprintf(out, "%s\n", add) < 0)
    ok = 0;
  ok = ok && !ferror(in);
  fclose(in);
  ok = fflush(out) == 0 && fsync(fd) == 0 && ok;
  ok = fclose(out) == 0 && ok;
  if (!ok || rename(tmp, path) < 0) {
    unlink(tmp);
    return -1;
  }
  return 0;
}

/* whether line is the entry of name */
static int
named(const char *line, const char *name)
{
  size_t n = strlen(name);

  return !strncmp(line, name, n) && line[n] == ':';
}

int
acct_has(const char *path, const char *name)
{
  char  line[LINE_MAX_ACCT];
  FILE *f     = fopen(path, "r");
  int   found = 0;

  if (!f)
    return 0;
  while (!found && fgets(line, sizeof(line), f))
    found = named(line, name);
  fclose(f);
  return found;
}

/* the first id from UID_FIRST that neither passwd nor group uses */
long
acct_free_id(void)
{
  const char *paths[] = {ARUU_PATH_PASSWD, ARUU_PATH_GROUP};
  char        line[LINE_MAX_ACCT], *f;
  long        top = UID_FIRST - 1, id;
  FILE       *fp;

  for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
    if (!(fp = fopen(paths[i], "r")))
      continue;
    while (fgets(line, sizeof(line), fp)) {
      /* the third field: name:x:id */
      if (!(f = strchr(line, ':')) || !(f = strchr(f + 1, ':')))
        continue;
      id = strtol(f + 1, NULL, 10);
      if (id > top && id < UID_LAST)
        top = id;
    }
    fclose(fp);
  }
  return top + 1 < UID_LAST ? top + 1 : -1;
}

const char *
acct_drop(const char *line, char *buf, size_t n, void *arg)
{
  (void)buf;
  (void)n;
  return named(line, arg) ? NULL : line;
}

/* a group line with name taken out of its members, and put in when it is
 * the group asked for and in says so */
const char *
acct_members(const char *line, char *buf, size_t n, void *arg)
{
  const struct membership *m = arg;
  char                     list[LINE_MAX_ACCT], *tok, *save;
  const char              *at  = line;
  size_t                   len = 0;
  int                      put = 0;

  /* name:x:gid: then the members */
  for (int colons = 0; colons < 3; colons++)
    if (!(at = strchr(at, ':')))
      return line;
    else
      at++;
  if (m->group && !named(line, m->group))
    return line;
  len = (size_t)(at - line);
  if (len >= n)
    return line;
  memcpy(buf, line, len);
  buf[len] = '\0';
  snprintf(list, sizeof(list), "%s", at);
  for (tok = strtok_r(list, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
    if (!*tok || !strcmp(tok, m->name))
      continue;
    len += (size_t)snprintf(buf + len, len < n ? n - len : 0, "%s%s", put++ ? "," : "", tok);
  }
  if (m->group && m->in)
    len += (size_t)snprintf(buf + len, len < n ? n - len : 0, "%s%s", put ? "," : "", m->name);
  return len < n ? buf : line;
}

/* a group file is the same wherever the rest of an account is kept */
int
acct_member(const char *group, const char *name, int in)
{
  struct membership m = {group, name, in};

  if (!acct_has(ARUU_PATH_GROUP, group) || !acct_has(ARUU_PATH_PASSWD, name)) {
    errno = ENOENT;
    return -1;
  }
  return acct_rewrite(ARUU_PATH_GROUP, acct_members, &m, NULL);
}
