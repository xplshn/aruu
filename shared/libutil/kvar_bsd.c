/* see LICENSE file for copyright and license details */
/* the tree of the bsds is numbered: a name is turned into the numbers of its place, and the kind
 * and the form of the variable are asked of the tree itself, which says how its value is read and
 * written */
#include "../source.h"
#include "../kvar.h"
#include "../util.h"

#include <sys/param.h>
#include <sys/sysctl.h>

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OID_FMT = 4 };

static int
oid_of(const char *name, int *mib, size_t *n)
{
  return sysctlnametomib(name, mib, n);
}

/* the kind of the variable, from the first word of what the tree answers of its form */
static int
oid_kind(const int *mib, size_t n, unsigned *kind)
{
  int    q[CTL_MAXNAME + 2] = {CTL_SYSCTL, OID_FMT};
  char   buf[BUFSIZ];
  size_t len = sizeof(buf);

  memcpy(q + 2, mib, n * sizeof(*mib));
  if (sysctl(q, n + 2, buf, &len, NULL, 0) < 0)
    return -1;
  memcpy(kind, buf, sizeof(*kind));
  return 0;
}

static char *
text_of(unsigned type, const void *p, size_t len)
{
  char   buf[64];
  size_t i;
  char  *out;

#define NUM(T, F, C)                                                                               \
  do {                                                                                             \
    T v;                                                                                           \
    if (len < sizeof(v))                                                                           \
      break;                                                                                       \
    memcpy(&v, p, sizeof(v));                                                                      \
    snprintf(buf, sizeof(buf), F, (C)v);                                                           \
    return estrdup(buf);                                                                           \
  } while (0)
  switch (type) {
    case CTLTYPE_INT:
    case CTLTYPE_S32:
      NUM(int32_t, "%d", int);
      break;
    case CTLTYPE_UINT:
    case CTLTYPE_U32:
      NUM(uint32_t, "%u", unsigned);
      break;
    case CTLTYPE_LONG:
      NUM(long, "%ld", long);
      break;
    case CTLTYPE_ULONG:
      NUM(unsigned long, "%lu", unsigned long);
      break;
    case CTLTYPE_S64:
      NUM(int64_t, "%" PRId64, int64_t);
      break;
    case CTLTYPE_U64:
      NUM(uint64_t, "%" PRIu64, uint64_t);
      break;
    case CTLTYPE_S8:
      NUM(int8_t, "%d", int);
      break;
    case CTLTYPE_U8:
      NUM(uint8_t, "%u", unsigned);
      break;
    case CTLTYPE_S16:
      NUM(int16_t, "%d", int);
      break;
    case CTLTYPE_U16:
      NUM(uint16_t, "%u", unsigned);
      break;
    case CTLTYPE_STRING:
      return estrndup(p, strnlen(p, len));
  }
  /* a record of the kernel is shown as its bytes, which is all that is known of it here */
  out = emalloc(len * 2 + 1);
  for (i = 0; i < len; i++)
    snprintf(out + i * 2, 3, "%02x", ((const unsigned char *)p)[i]);
  return out;
}

int
kvar_get(const char *name, char **value)
{
  int      mib[CTL_MAXNAME];
  size_t   n = CTL_MAXNAME, len = 0;
  unsigned kind;
  void    *buf;

  if (oid_of(name, mib, &n) < 0 || oid_kind(mib, n, &kind) < 0)
    return -1;
  if ((kind & CTLTYPE) == CTLTYPE_NODE) {
    errno = EISDIR;
    return -1;
  }
  /* the size is asked first, and a little more is given: a string can grow between the two calls */
  if (sysctl(mib, n, NULL, &len, NULL, 0) < 0)
    return -1;
  len += 64;
  buf = emalloc(len);
  if (sysctl(mib, n, buf, &len, NULL, 0) < 0) {
    free(buf);
    return -1;
  }
  *value = text_of(kind & CTLTYPE, buf, len);
  free(buf);
  return 0;
}

int
kvar_set(const char *name, const char *value)
{
  int      mib[CTL_MAXNAME];
  size_t   n = CTL_MAXNAME;
  unsigned kind;
  char    *end;
  union {
    int8_t        i8;
    int16_t       i16;
    int32_t       i32;
    int64_t       i64;
    long          l;
    uint8_t       u8;
    uint16_t      u16;
    uint32_t      u32;
    uint64_t      u64;
    unsigned long ul;
  } v;
  size_t size;

  if (oid_of(name, mib, &n) < 0 || oid_kind(mib, n, &kind) < 0)
    return -1;
  errno = 0;
#define SET(F, CONV)                                                                               \
  do {                                                                                             \
    size = sizeof(v.F);                                                                            \
    v.F  = CONV(value, &end, 0);                                                                   \
    if (errno || *end || end == value)                                                             \
      goto bad;                                                                                    \
    return sysctl(mib, n, NULL, NULL, &v.F, size);                                                 \
  } while (0)
  switch (kind & CTLTYPE) {
    case CTLTYPE_STRING:
      return sysctl(mib, n, NULL, NULL, value, strlen(value) + 1);
    case CTLTYPE_INT:
    case CTLTYPE_S32:
      SET(i32, strtol);
    case CTLTYPE_UINT:
    case CTLTYPE_U32:
      SET(u32, strtoul);
    case CTLTYPE_LONG:
      SET(l, strtol);
    case CTLTYPE_ULONG:
      SET(ul, strtoul);
    case CTLTYPE_S64:
      SET(i64, strtoll);
    case CTLTYPE_U64:
      SET(u64, strtoull);
    case CTLTYPE_S8:
      SET(i8, strtol);
    case CTLTYPE_U8:
      SET(u8, strtoul);
    case CTLTYPE_S16:
      SET(i16, strtol);
    case CTLTYPE_U16:
      SET(u16, strtoul);
  }
  errno = EINVAL;
  return -1;
bad:
  errno = EINVAL;
  return -1;
}
