/* see LICENSE file for copyright and license details */
/* freebsds libc reads people from two hash files made of master.passwd: pwd.db, which anyone reads and
 * holds no hash, and spwd.db. each line is kept three times, by name, by place in the file and by uid.
 * passwd is written beside them for whatever reads the text */
#include "../source.h"
#include "../passwd.h"
#include "../paths.h"
#include "../util.h"

#include <db.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

/* the fields of a line of master.passwd, in its order */
enum { NAME, HASH, UID, GID, CLASS, CHANGE, EXPIRE, GECOS, DIR_, SHELL, NFIELDS };

#define KEY(tag)    _PW_VERSIONED(tag, _PWD_CURRENT_VERSION)
#define TMP_SUFFIX  ".tmp"
#define MODE_PUBLIC 0644
#define MODE_SECRET 0600

struct record {
  char   b[LINE_MAX * 2];
  size_t n;
};

static void
text(struct record *r, const char *s)
{
  size_t n = strlen(s) + 1;

  memcpy(r->b + r->n, s, n);
  r->n += n;
}

/* numbers are big endian whatever the machine */
static void
number(struct record *r, uint32_t v)
{
  v = htonl(v);
  memcpy(r->b + r->n, &v, sizeof(v));
  r->n += sizeof(v);
}

static void
record(struct record *r, char *const *f, const char *hash, uint32_t set)
{
  r->n = 0;
  text(r, f[NAME]);
  text(r, hash);
  number(r, (uint32_t)strtoul(f[UID], NULL, 10));
  number(r, (uint32_t)strtoul(f[GID], NULL, 10));
  number(r, (uint32_t)strtol(f[CHANGE], NULL, 10));
  text(r, f[CLASS]);
  text(r, f[GECOS]);
  text(r, f[DIR_]);
  text(r, f[SHELL]);
  number(r, (uint32_t)strtol(f[EXPIRE], NULL, 10));
  number(r, set);
}

static int
put(DB *db, int tag, const void *what, size_t n, const struct record *r)
{
  char k[LINE_MAX + 1];
  DBT  key, data;

  k[0] = (char)KEY(tag);
  memcpy(k + 1, what, n);
  key.data  = k;
  key.size  = n + 1;
  data.data = (void *)r->b;
  data.size = r->n;
  /* the first line of a name or a uid is the one the libc answers with */
  return db->put(db, &key, &data, R_NOOVERWRITE) < 0 ? -1 : 0;
}

static int
store(DB *db, char *const *f, uint32_t place, const struct record *r)
{
  uint32_t at  = htonl(place);
  uint32_t uid = htonl((uint32_t)strtoul(f[UID], NULL, 10));

  return put(db, _PW_KEYBYNAME, f[NAME], strlen(f[NAME]), r) < 0
                 || put(db, _PW_KEYBYNUM, &at, sizeof(at), r) < 0
                 || put(db, _PW_KEYBYUID, &uid, sizeof(uid), r) < 0
             ? -1
             : 0;
}

/* a new database at path, which says what form its records have */
static DB *
create(const char *path, mode_t mode)
{
  static const char version = _PWD_CURRENT_VERSION;
  HASHINFO          info    = {4096, 32, 256, 2048 * 1024, NULL, BIG_ENDIAN};
  DBT               key     = {(void *)_PWD_VERSION_KEY, sizeof(_PWD_VERSION_KEY) - 1};
  DBT               data    = {(void *)&version, 1};
  DB               *db;

  unlink(path);
  if (!(db = dbopen(path, O_RDWR | O_CREAT | O_EXCL, mode, DB_HASH, &info)))
    return NULL;
  if (db->put(db, &key, &data, 0) < 0) {
    db->close(db);
    return NULL;
  }
  return db;
}

/* the fields of line cut apart, and which of them are not empty as the libc counts them. -1 for a
 * line that is not an entry */
static int
split(char *line, char **f, uint32_t *set)
{
  static const int bit[NFIELDS] = {_PWF_NAME,   _PWF_PASSWD, _PWF_UID,   _PWF_GID, _PWF_CLASS,
                                   _PWF_CHANGE, _PWF_EXPIRE, _PWF_GECOS, _PWF_DIR, _PWF_SHELL};
  int              i;

  *set = 0;
  for (i = 0; i < NFIELDS; i++) {
    if (!(f[i] = strsep(&line, ":")))
      return -1;
    if (*f[i])
      *set |= (uint32_t)bit[i];
  }
  return line || !*f[NAME] || !*f[UID] || !*f[GID] ? -1 : 0;
}

/* each entry of in put into the three files. -1 said on stderr */
static int
convert(FILE *in, DB *open_db, DB *secret_db, FILE *plain)
{
  char         *line = NULL, *f[NFIELDS], *p;
  size_t        cap  = 0;
  ssize_t       len;
  uint32_t      set, place = 0;
  struct record r;
  int           status = 0, no;

  for (no = 1; !status && (len = getline(&line, &cap, in)) >= 0; no++) {
    if (len > 0 && line[len - 1] == '\n')
      line[--len] = '\0';
    p = line + strspn(line, " \t");
    if (!*p || *p == '#')
      continue;
    /* + and - lines ask for nis, which is not kept */
    if (len >= LINE_MAX || *line == '+' || *line == '-' || split(line, f, &set) < 0) {
      weprintf("%s: line %d is not an entry\n", ARUU_BSD_PATH_MASTER_PASSWD, no);
      return -1;
    }
    place++;
    record(&r, f, "*", set);
    status = store(open_db, f, place, &r);
    record(&r, f, f[HASH], set);
    if (!status)
      status = store(secret_db, f, place, &r);
    if (!status
        && fprintf(plain, "%s:*:%s:%s:%s:%s:%s\n", f[NAME], f[UID], f[GID], f[GECOS], f[DIR_], f[SHELL])
               < 0)
      status = -1;
    if (status)
      weprintf("user databases:");
  }
  free(line);
  return status;
}

int
pw_mkdb(void)
{
  static const char *const path[] = {ARUU_PATH_PWD_DB, ARUU_PATH_SPWD_DB, ARUU_PATH_PASSWD};
  static const char *const tmp[]
      = {ARUU_PATH_PWD_DB TMP_SUFFIX, ARUU_PATH_SPWD_DB TMP_SUFFIX, ARUU_PATH_PASSWD TMP_SUFFIX};
  DB    *open_db = NULL, *secret_db = NULL;
  FILE  *in, *plain = NULL;
  mode_t mask;
  size_t i;
  int    status = -1;

  /* the lock vipw and chpass take on the same file */
  if (!(in = fopen(ARUU_BSD_PATH_MASTER_PASSWD, "r")) || flock(fileno(in), LOCK_EX) < 0) {
    weprintf("%s:", ARUU_BSD_PATH_MASTER_PASSWD);
    if (in)
      fclose(in);
    return -1;
  }
  mask      = umask(0);
  open_db   = create(tmp[0], MODE_PUBLIC);
  secret_db = open_db ? create(tmp[1], MODE_SECRET) : NULL;
  unlink(tmp[2]);
  if (secret_db)
    plain = fopen(tmp[2], "wx");
  if (!plain)
    weprintf("user databases:");
  else if (fchmod(fileno(plain), MODE_PUBLIC) < 0)
    weprintf("%s:", tmp[2]);
  else
    status = convert(in, open_db, secret_db, plain);
  umask(mask);

  if (open_db && open_db->close(open_db) < 0)
    status = -1;
  if (secret_db && secret_db->close(secret_db) < 0)
    status = -1;
  if (plain && fclose(plain) != 0)
    status = -1;
  for (i = 0; i < sizeof(path) / sizeof(path[0]); i++) {
    if (!status && rename(tmp[i], path[i]) < 0) {
      weprintf("rename %s:", path[i]);
      status = -1;
    }
    unlink(tmp[i]);
  }
  fclose(in);
  return status;
}
