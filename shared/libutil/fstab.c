/* see LICENSE file for copyright and license details */
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../fstab.h"
#include "../text.h"
#include "../util.h"

/* a name is written with a backslash and three octal digits for what a blank
 * or a backslash would be in it, so that a field holds no blank */
static char *
decode_field(const char *s, size_t len)
{
  char  *out = emalloc(len + 1);
  size_t i, n = 0;

  for (i = 0; i < len; i++) {
    if (s[i] == '\\' && i + 3 < len && s[i + 1] >= '0' && s[i + 1] <= '7' && s[i + 2] >= '0'
        && s[i + 2] <= '7' && s[i + 3] >= '0' && s[i + 3] <= '7') {
      out[n++] = (char)((s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0'));
      i += 3;
    } else {
      out[n++] = s[i];
    }
  }
  out[n] = '\0';
  return out;
}

/* the fields of a line, separated by blanks, the blanks made into nul bytes.
 * fields past max are not looked at */
static size_t
split(char *line, char **tok, size_t max)
{
  size_t n = 0;
  char  *p = line;

  while (n < max) {
    while (*p == ' ' || *p == '\t')
      p++;
    if (*p == '\0' || *p == '\n')
      break;
    tok[n++] = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\n')
      p++;
    if (*p)
      *p++ = '\0';
  }
  return n;
}

static int
number(const char *s, int *out)
{
  char *end;
  long  v;

  errno = 0;
  v     = strtol(s, &end, 10);
  if (end == s || *end != '\0' || errno || v < INT_MIN || v > INT_MAX)
    return 0;
  *out = (int)v;
  return 1;
}

int
fstab_next(FILE *fp, struct FsTabEntry *e)
{
  char   *line = NULL, *tok[6];
  size_t  cap = 0, ntok = 0;
  ssize_t n    = 0;
  int     freq = 0, passno = 0, rc = 0;

  while ((n = agetline(&line, &cap, fp)) >= 0) {
    e->line++;
    ntok = split(line, tok, sizeof(tok) / sizeof(tok[0]));
    if (ntok == 0 || tok[0][0] == '#')
      continue;
    if (ntok < 4) {
      weprintf("fstab line %zu: fewer than four fields\n", e->line);
      continue;
    }
    freq = passno = 0;
    if ((ntok > 4 && !number(tok[4], &freq)) || (ntok > 5 && !number(tok[5], &passno))) {
      weprintf("fstab line %zu: the freq and passno fields are numbers\n", e->line);
      continue;
    }
    e->fsname = decode_field(tok[0], strlen(tok[0]));
    e->dir    = decode_field(tok[1], strlen(tok[1]));
    e->type   = decode_field(tok[2], strlen(tok[2]));
    e->opts   = decode_field(tok[3], strlen(tok[3]));
    e->freq   = freq;
    e->passno = passno;
    rc        = 1;
    break;
  }
  if (n < 0)
    rc = ferror(fp) ? -1 : 0;
  free(line);
  return rc;
}

void
fstab_free(struct FsTabEntry *e)
{
  free(e->fsname);
  free(e->dir);
  free(e->type);
  free(e->opts);
  e->fsname = e->dir = e->type = e->opts = NULL;
}

int
fstab_has(const char *opts, const char *name)
{
  size_t      len = strlen(name);
  const char *p   = opts, *end;
  size_t      tl;

  while (*p) {
    end = strchr(p, ',');
    tl  = end ? (size_t)(end - p) : strlen(p);
    if (tl >= len && strncmp(p, name, len) == 0 && (tl == len || p[len] == '='))
      return 1;
    if (!end)
      break;
    p = end + 1;
  }
  return 0;
}
