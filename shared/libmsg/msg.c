/* see LICENSE file for copyright and license details */
/* the locale in use: its catalog, the names found in it, and the values put into a text. a catalog
 * is a name and its text, each ended by a zero byte, in the order of strcmp. it is mapped read
 * only, so programs share its pages, and stays mapped once taken: text already handed out points
 * into it */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../aruu_paths.h"
#include "../msg.h"
#include "msg_int.h"

struct catalog {
  const char *map; /* NULL: english */
  size_t      size;
  dev_t       dev;
  ino_t       ino;
  time_t      mtime;
  long        mtime_ns;
};

unsigned msg_loads = 1;

static struct catalog used;
static char           used_name[MSG_NAME] = MSG_ENGLISH;
static char           used_path[PATH_MAX];

/* a program running with more than its rights of its person takes nothing from the environment */
static bool
elevated(void)
{
  return getuid() != geteuid() || getgid() != getegid();
}

/* the folders catalogs are in, a colon between them */
static const char *
catalog_dirs(void)
{
  const char *dirs = elevated() ? NULL : getenv("LOCALE_DIR");

  return dirs && *dirs ? dirs : ARUU_PATH_LOCALE;
}

/* the folder at *at into dir, and *at past it; false past the last */
static bool
next_dir(const char **at, char *dir, size_t size)
{
  size_t n;

  while (**at == ':')
    ++*at;
  if (!**at)
    return false;
  n = strcspn(*at, ":");
  snprintf(dir, size, "%.*s", (int)n, *at);
  *at += n;
  return true;
}

/* the path of the catalog called name in the first folder that has it. without one, false, and
 * the path it would have in the first folder, to be said */
static bool
catalog_find(const char *name, char *path, size_t size)
{
  const char *at = catalog_dirs();
  char        dir[PATH_MAX], first[PATH_MAX] = "";
  struct stat st;

  while (next_dir(&at, dir, sizeof dir)) {
    if ((size_t)snprintf(path, size, "%s/%s", dir, name) >= size)
      continue;
    if (!stat(path, &st))
      return true;
    if (!*first)
      snprintf(first, sizeof first, "%s", path);
  }
  snprintf(path, size, "%s", first);
  return false;
}

/* letters, digits and dashes, so a name is never a path */
static bool
name_is(const char *name)
{
  size_t i;

  for (i = 0; name[i]; i++)
    if (i + 1 >= MSG_NAME
        || !(islower((unsigned char)name[i]) || isdigit((unsigned char)name[i]) || name[i] == '-'))
      return false;
  return i > 0;
}

/* the record after the one at p, or NULL when p is the last */
static const char *
next_record(const char *p, const char *end)
{
  p += strlen(p) + 1;
  p += strlen(p) + 1;
  return p < end ? p : NULL;
}

/* every record whole and its names in order */
static bool
catalog_sound(const char *map, size_t size)
{
  const char *p = map, *end = map + size, *last = NULL;
  size_t      zeros = 0, i;

  if (!size || map[size - 1])
    return false;
  for (i = 0; i < size; i++)
    zeros += !map[i];
  if (zeros % 2)
    return false;
  for (; p; p = next_record(p, end)) {
    if (!*p || (last && strcmp(last, p) >= 0))
      return false;
    last = p;
  }
  return true;
}

static bool
catalog_map(const char *path, struct catalog *c)
{
  struct stat st;
  void       *map;
  int         fd;

  if ((fd = open(path, O_RDONLY)) < 0) {
    fprintf(stderr, "msg: %s: %s\n", path, strerror(errno));
    return false;
  }
  if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) {
    fprintf(stderr, "msg: %s: not a catalog\n", path);
    close(fd);
    return false;
  }
  map = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (map == MAP_FAILED) {
    fprintf(stderr, "msg: %s: %s\n", path, strerror(errno));
    return false;
  }
  if (!catalog_sound(map, (size_t)st.st_size)) {
    fprintf(stderr, "msg: %s: the catalog is cut short or damaged\n", path);
    munmap(map, (size_t)st.st_size);
    return false;
  }
  *c = (struct catalog
  ){map, (size_t)st.st_size, st.st_dev, st.st_ino, st.st_mtim.tv_sec, st.st_mtim.tv_nsec};
  return true;
}

/* the file of the catalog in use is as it was when taken */
static bool
same_file(const char *path)
{
  struct stat st;

  return used.map && !strcmp(path, used_path) && !stat(path, &st) && st.st_dev == used.dev
         && st.st_ino == used.ino && (size_t)st.st_size == used.size
         && st.st_mtim.tv_sec == used.mtime && st.st_mtim.tv_nsec == used.mtime_ns;
}

bool
msg_set(const char *name)
{
  struct catalog c = {0};
  char           path[PATH_MAX];

  if (!name_is(name)) {
    fprintf(stderr, "msg: %s is not the name of a locale\n", name);
    return false;
  }
  if (strcmp(name, MSG_ENGLISH)) {
    /* one that is nowhere is said by the map of the path it would have */
    catalog_find(name, path, sizeof path);
    if (!*path) {
      fprintf(stderr, "msg: %s: the path of its catalog is too long\n", name);
      return false;
    }
    if (same_file(path))
      return true;
    if (!catalog_map(path, &c))
      return false;
    memcpy(used_path, path, sizeof used_path);
  } else if (!used.map) {
    return true;
  }
  used = c;
  snprintf(used_name, sizeof used_name, "%s", name);
  msg_loads++;
  return true;
}

const char *
msg_locale(void)
{
  return used_name;
}

static int
by_name(const void *a, const void *b)
{
  return strcmp(a, b);
}

static bool
listed(char (*names)[MSG_NAME], int n, const char *name)
{
  int i;

  for (i = 0; i < n; i++)
    if (!strcmp(names[i], name))
      return true;
  return false;
}

int
msg_locales(char (*names)[MSG_NAME], int max)
{
  const char    *at = catalog_dirs();
  char           path[PATH_MAX];
  struct dirent *e;
  DIR           *dir;
  int            n = 0;

  if (max < 1)
    return 0;
  snprintf(names[n++], MSG_NAME, "%s", MSG_ENGLISH);
  while (next_dir(&at, path, sizeof path)) {
    /* with no catalog installed there is no directory, and english is all there is */
    if (!(dir = opendir(path))) {
      if (errno != ENOENT)
        fprintf(stderr, "msg: %s: %s\n", path, strerror(errno));
      continue;
    }
    /* a name with a dot is the catalog of one program, not a locale */
    while (n < max && (e = readdir(dir)))
      if (name_is(e->d_name) && !listed(names, n, e->d_name))
        snprintf(names[n++], MSG_NAME, "%.*s", MSG_NAME - 1, e->d_name);
    closedir(dir);
  }
  qsort(names + 1, (size_t)n - 1, sizeof *names, by_name);
  return n;
}

/* text names only values the program passes */
static bool
fits(const char *text, unsigned char values)
{
  for (; (text = strchr(text, '{')); text++) {
    if (text[1] == 'n' && text[2] == '}') {
      if (!(values & MSG_COUNTED))
        return false;
    } else if (isdigit((unsigned char)text[1]) && text[2] == '}'
               && text[1] - '0' >= (values & ~MSG_COUNTED)) {
      return false;
    }
  }
  return true;
}

static void
lacks(const char *path, const char *key)
{
  fprintf(stderr, "msg: %s: no %s, so it is in english\n", path, key);
}

/* the names of a domain and of the catalog are in one order: one walk finds them all */
void
msg_find(struct msg_domain *d)
{
  const char    *p = used.map, *end = p ? p + used.size : NULL, *from = used_path;
  char           name[PATH_MAX], path[PATH_MAX];
  struct catalog own = {0};
  int            i;

  for (i = 0; i < d->n; i++)
    d->text[i] = d->en[i];
  d->seen = msg_loads;
  if (!p)
    return;
  /* a catalog of this file alone, where a program built apart has one. it stays mapped, as text
   * handed out points into it */
  if ((size_t)snprintf(name, sizeof name, "%s.%s", used_name, d->file) < sizeof name
      && catalog_find(name, path, sizeof path) && catalog_map(path, &own)) {
    p    = own.map;
    end  = own.map + own.size;
    from = path;
  }
  for (i = 0; p && i < d->n;) {
    const char *text = p + strlen(p) + 1;
    int         c    = strcmp(d->keys[i], p);

    if (c > 0) {
      p = next_record(p, end);
      continue;
    }
    if (c < 0) {
      lacks(from, d->keys[i]);
    } else {
      if (fits(text, d->values[i]))
        d->text[i] = text;
      else
        fprintf(
            stderr,
            "msg: %s: %s names a value the program does not pass, so it is in english\n",
            from,
            p
        );
      p = next_record(p, end);
    }
    i++;
  }
  for (; i < d->n; i++)
    lacks(from, d->keys[i]);
}

size_t
msg_put(char *buf, size_t size, size_t at, const char *s, size_t n)
{
  if (at + 1 < size)
    memcpy(buf + at, s, at + n < size ? n : size - 1 - at);
  return at + n;
}

size_t
msg_end(char *buf, size_t size, size_t at)
{
  if (size)
    buf[at < size ? at : size - 1] = '\0';
  return at;
}

static size_t
fill(char *buf, size_t size, const char *count, const char *text, const char *const *values)
{
  size_t at = 0;

  while (*text) {
    const char *value = NULL;

    if (text[0] == '{' && text[1] && text[2] == '}') {
      if (text[1] == 'n')
        value = count;
      else if (isdigit((unsigned char)text[1]) && values)
        value = values[text[1] - '0'];
    }
    if (value) {
      at = msg_put(buf, size, at, value, strlen(value));
      text += 3;
    } else {
      at = msg_put(buf, size, at, text++, 1);
    }
  }
  return msg_end(buf, size, at);
}

size_t
msg_fill(char *buf, size_t size, const char *text, const char *const *values)
{
  return fill(buf, size, NULL, text, values);
}

size_t
msg_count(
    char *buf, size_t size, long count, const char *one, const char *many, const char *const *values
)
{
  char digits[24], shown[32];

  snprintf(digits, sizeof digits, "%ld", count);
  msg_number(shown, sizeof shown, digits);
  return fill(buf, size, shown, count == 1 ? one : many, values);
}

/* the names a system gives a locale that are one of ours */
static const char *
alias(const char *name)
{
  static const struct {
    const char *from, *to;
  } known[] = {
      {"", MSG_ENGLISH},
      {"c", MSG_ENGLISH},
      {"posix", MSG_ENGLISH},
      {"en", MSG_ENGLISH},
      {"es-ar", "es-ar-sgo"},
  };
  size_t i;

  for (i = 0; i < sizeof known / sizeof *known; i++)
    if (!strcmp(name, known[i].from))
      return known[i].to;
  return name;
}

/* es_AR.UTF-8 is es-ar */
static void
plain(const char *from, char *to, size_t size)
{
  size_t i;

  for (i = 0; i + 1 < size && from[i] && from[i] != '.' && from[i] != '@' && from[i] != '\n'; i++)
    to[i] = from[i] == '_' ? '-' : (char)tolower((unsigned char)from[i]);
  to[i] = '\0';
}

void
msg_env(void)
{
  static const char *const vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
  const char              *file, *value = NULL;
  char                     line[MSG_NAME], name[MSG_NAME];
  FILE                    *f;
  size_t                   i;

  if (elevated())
    return;
  if ((file = getenv("LOCALE_FILE")) && *file) {
    if ((f = fopen(file, "r"))) {
      value = fgets(line, sizeof line, f);
      fclose(f);
    }
    if (!value)
      fprintf(stderr, "msg: %s: cannot read the locale of the session\n", file);
  }
  for (i = 0; !value && i < sizeof vars / sizeof *vars; i++)
    if ((value = getenv(vars[i])) && !*value)
      value = NULL;
  plain(value ? value : "", name, sizeof name);
  msg_set(alias(name));
}
