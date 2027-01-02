/* see LICENSE file for copyright and license details */

/* archives in the long-name form and in the system v form, thin ones included, and reading of
 * the bsd long names. what is written is the same for the same input: no
 * dates, owners or permissions */

// realpath is an xsi name
#include "xsi.h"

#include "archive.h"

#include "../elffmt.h"
#include "util.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BSD_NAME  "#1/"
#define BSD_INDEX "__.SYMDEF"

struct Buffer {
  char  *data;
  size_t len, cap;
};

static void
append(struct Buffer *b, const void *data, size_t n)
{
  if (b->len + n > b->cap) {
    b->cap  = 2 * (b->len + n) + 64;
    b->data = erealloc(b->data, b->cap);
  }
  memcpy(b->data + b->len, data, n);
  b->len += n;
}

const char *
ar_base_name(const char *path)
{
  const char *slash = strrchr(path, '/');

  return slash ? slash + 1 : path;
}

/* the directory of a path, with its slash, or nothing */
static char *
dir_of(const char *path)
{
  return estrndup(path, ar_base_name(path) - path);
}

static char *
join(const char *a, const char *b, size_t blen)
{
  size_t alen = strlen(a);
  char  *s    = emalloc(alen + blen + 1);

  memcpy(s, a, alen);
  memcpy(s + alen, b, blen);
  s[alen + blen] = '\0';
  return s;
}

unsigned char *
ar_read_file(const char *path, uint64_t *size)
{
  FILE          *f = fopen(path, "rb");
  unsigned char *data;
  struct stat    st;

  if (!f || fstat(fileno(f), &st) < 0)
    eprintf("%s:", path);
  if (!S_ISREG(st.st_mode))
    eprintf("%s: not a file\n", path);
  data = emalloc(st.st_size ? st.st_size : 1);
  if (st.st_size && fread(data, 1, st.st_size, f) != (size_t)st.st_size)
    eprintf("%s: cannot be read whole\n", path);
  fclose(f);
  *size = st.st_size;
  return data;
}

void
ar_insert(struct Archive *a, size_t at, struct Member m)
{
  if (a->n == a->cap) {
    a->cap = 2 * a->cap + 16;
    a->v   = ereallocarray(a->v, a->cap, sizeof(*a->v));
  }
  memmove(a->v + at + 1, a->v + at, (a->n - at) * sizeof(*a->v));
  ++a->n;
  a->v[at] = m;
}

uint64_t
ar_decimal(const char *field, size_t n)
{
  uint64_t v = 0;

  for (size_t i = 0; i < n && field[i] >= '0' && field[i] <= '9'; ++i)
    v = 10 * v + (field[i] - '0');
  return v;
}

/* reads the archive at path, returns 0 when there is none */
int
ar_load(struct Archive *a, const char *path)
{
  struct stat          st;
  const unsigned char *data, *names    = NULL;
  uint64_t             size, names_len = 0;
  char                *dir;

  if (stat(path, &st) < 0)
    return 0;
  data = ar_read_file(path, &size);
  if (size < MAGIC_LEN || (memcmp(data, MAGIC, MAGIC_LEN) && memcmp(data, THIN, MAGIC_LEN)))
    eprintf("%s: not an archive\n", path);
  a->thin = !memcmp(data, THIN, MAGIC_LEN);
  dir     = dir_of(path);
  for (uint64_t at = MAGIC_LEN; at < size;) {
    const struct Header *h    = (const struct Header *)(data + at);
    struct Member        m    = {0};
    const char          *name = h->name;
    size_t               len  = sizeof(h->name);
    uint64_t             have, skip;
    int                  special;

    if (size - at < sizeof(*h) || memcmp(h->end, HDR_END, 2))
      eprintf("%s: damaged at %llu\n", path, (unsigned long long)at);
    at += sizeof(*h);
    m.size = ar_decimal(h->size, sizeof(h->size));
    while (len && name[len - 1] == ' ')
      --len;
    special = (len == 1 && name[0] == '/') || (len == 2 && !memcmp(name, "//", 2))
              || (len == 7 && !memcmp(name, "/SYM64/", 7));
    /* a thin archive holds only its own tables */
    have = a->thin && !special ? 0 : m.size;
    if (have > size - at)
      eprintf("%s: cut short\n", path);
    m.data = data + at;
    m.hdr  = h;
    at += have + (have & 1);
    if (special) {
      if (len == 2) {
        names     = m.data;
        names_len = m.size;
      }
      continue;
    }
    if (name[0] == '/') {
      uint64_t off = ar_decimal(name + 1, len - 1), end = off;

      if (!names || off >= names_len)
        eprintf("%s: a long name is missing\n", path);
      while (end < names_len && names[end] != '\n')
        ++end;
      if (end > off && names[end - 1] == '/')
        --end;
      name = (const char *)names + off;
      len  = end - off;
    } else if (len > 3 && !memcmp(name, BSD_NAME, 3)) {
      skip = ar_decimal(name + 3, len - 3);
      if (skip > have)
        eprintf("%s: cut short\n", path);
      name = (const char *)m.data;
      len  = strnlen(name, skip);
      m.data += skip;
      m.size -= skip;
    } else if (len && name[len - 1] == '/') {
      --len;
    }
    m.name = a->thin && name[0] != '/' ? join(dir, name, len) : estrndup(name, len);
    if (a->thin)
      m.data = NULL;
    if (strncmp(m.name, BSD_INDEX, strlen(BSD_INDEX)))
      ar_insert(a, a->n, m);
  }
  free(dir);
  return 1;
}

void
ar_fill(struct Member *m)
{
  if (!m->data)
    m->data = ar_read_file(m->name, &m->size);
}

/* the name a thin archive in dir keeps for the file at path */
static char *
relative_to(const char *dir, const char *path)
{
  struct Buffer b = {0};
  char         *pdir, *from, *to;
  const char   *name   = ar_base_name(path);
  size_t        common = 0, i;

  if (path[0] == '/')
    return estrdup(path);
  pdir = dir_of(path);
  from = realpath(*dir ? dir : ".", NULL);
  to   = realpath(*pdir ? pdir : ".", NULL);
  if (!from || !to)
    eprintf("%s:", path);
  for (i = 0;; ++i) {
    if ((!from[i] || from[i] == '/') && (!to[i] || to[i] == '/'))
      common = i;
    if (!from[i] || from[i] != to[i])
      break;
  }
  for (i = common; from[i]; ++i)
    if (from[i] == '/' && from[i + 1])
      append(&b, "../", 3);
  if (to[common]) {
    const char *rest = to + common + (to[common] == '/');

    if (*rest) {
      append(&b, rest, strlen(rest));
      append(&b, "/", 1);
    }
  }
  append(&b, name, strlen(name) + 1);
  free(pdir);
  free(from);
  free(to);
  return b.data;
}

struct Index {
  struct Buffer names;
  struct Buffer owners; /* a size_t member number for each name */
  size_t        n;
  int           objects;
};

static uint64_t
field(const unsigned char *p, unsigned n, int be)
{
  uint64_t v = 0;

  for (unsigned i = 0; i < n; ++i)
    v = v << 8 | p[be ? i : n - 1 - i];
  return v;
}

/* the symbols that make a linker take this member */
static void
index_member(struct Index *x, const struct Member *m, size_t number)
{
  const unsigned char *d = m->data, *sh;
  uint64_t             shoff, shnum, shentsize, size = m->size;
  int                  wide, be;
  unsigned             w, symsize;

  if (size < 64 || memcmp(d, "\177ELF", 4))
    return;
  wide = d[4] == ELFCLASS64;
  be   = d[5] == 2;
  if (field(d + 16, 2, be) != ET_REL)
    return;
  x->objects = 1;
  w          = wide ? 8 : 4;
  symsize    = wide ? 24 : 16;
  shentsize  = field(d + (wide ? 58 : 46), 2, be);
  shnum      = field(d + (wide ? 60 : 48), 2, be);
  shoff      = field(d + (wide ? 40 : 32), w, be);
  if (!shoff || shentsize < (wide ? 64u : 40u) || shoff > size || shentsize > size - shoff)
    return;
  sh = d + shoff;
  /* a count too large for the header is in the first section */
  if (!shnum)
    shnum = field(sh + (wide ? 32 : 20), w, be);
  if (shnum > (size - shoff) / shentsize)
    eprintf("%s: the section table is cut short\n", m->name);
  for (uint64_t i = 0; i < shnum; ++i) {
    const unsigned char *s = sh + i * shentsize, *str;
    uint64_t             off, len, link, stroff, strsize;

    if (field(s + 4, 4, be) != SHT_SYMTAB)
      continue;
    off  = field(s + (wide ? 24 : 16), w, be);
    len  = field(s + (wide ? 32 : 20), w, be);
    link = field(s + (wide ? 40 : 24), 4, be);
    if (link >= shnum || off > size || len > size - off)
      eprintf("%s: the symbol table is damaged\n", m->name);
    stroff  = field(sh + link * shentsize + (wide ? 24 : 16), w, be);
    strsize = field(sh + link * shentsize + (wide ? 32 : 20), w, be);
    if (stroff > size || strsize > size - stroff)
      eprintf("%s: the string table is damaged\n", m->name);
    str = d + stroff;
    for (uint64_t k = 1; k < len / symsize; ++k) {
      const unsigned char *sym   = d + off + k * symsize;
      uint64_t             name  = field(sym, 4, be);
      unsigned             bind  = sym[wide ? 4 : 12] >> 4;
      unsigned             shndx = field(sym + (wide ? 6 : 14), 2, be);
      size_t               n;

      if (shndx == SHN_UNDEF || bind == STB_LOCAL || !name || name >= strsize)
        continue;
      n = strnlen((const char *)str + name, strsize - name);
      append(&x->names, str + name, n);
      append(&x->names, "", 1);
      append(&x->owners, &number, sizeof(number));
      ++x->n;
    }
  }
}

/* the table of long names has no mode, and no dates or owners with it */
static void
header(FILE *f, const char *name, uint64_t size, const char *mode)
{
  struct Header h;
  char          s[24];
  int           n;

  memset(&h, ' ', sizeof(h));
  memcpy(h.name, name, strlen(name));
  if (mode) {
    h.date[0] = h.uid[0] = h.gid[0] = '0';
    memcpy(h.mode, mode, strlen(mode));
  }
  n = snprintf(s, sizeof(s), "%llu", (unsigned long long)size);
  if (n > (int)sizeof(h.size))
    eprintf("a member is too large for an archive\n");
  memcpy(h.size, s, n);
  memcpy(h.end, HDR_END, 2);
  fwrite(&h, 1, sizeof(h), f);
}

static void
put_be(FILE *f, uint64_t v, unsigned n)
{
  while (n--)
    putc(v >> (8 * n) & 0xff, f);
}

/* written aside and moved over the old one, whose members are still in use */
void
ar_save(struct Archive *a, const char *path, int indexed)
{
  struct Index  x     = {0};
  struct Buffer longs = {0};
  char        **names = ecalloc(a->n ? a->n : 1, sizeof(*names));
  char         *dir   = dir_of(path), *temp;
  uint64_t      at, table = 0;
  unsigned      w = 4;
  struct stat   st;
  mode_t        mode;
  FILE         *f = NULL;
  int           fd;

  for (size_t i = 0; i < a->n; ++i) {
    struct Member *m    = &a->v[i];
    char          *name = a->thin ? relative_to(dir, m->name) : estrdup(m->name);
    size_t         len  = strlen(name);
    char           s[24];

    if (a->thin || len > 15 || strchr(name, '/')) {
      snprintf(s, sizeof(s), "/%zu", longs.len);
      append(&longs, name, len);
      append(&longs, "/\n", 2);
      names[i] = estrdup(s);
    } else {
      names[i] = join(name, "/", 1);
    }
    free(name);
    ar_fill(m);
    if (indexed)
      index_member(&x, m, i);
  }
  if (longs.len & 1)
    append(&longs, "\n", 1);

  /* offsets of four bytes while they are enough */
  for (;; w = 8) {
    if (x.objects) {
      table = w + x.n * w + x.names.len;
      table += table & 1;
    }
    at = MAGIC_LEN + (table ? sizeof(struct Header) + table : 0)
         + (longs.len ? sizeof(struct Header) + longs.len : 0);
    for (size_t i = 0; i < a->n; ++i) {
      a->v[i].at = at;
      at += sizeof(struct Header);
      if (!a->thin)
        at += a->v[i].size + (a->v[i].size & 1);
    }
    if (w == 8 || !a->n || a->v[a->n - 1].at <= UINT32_MAX)
      break;
  }

  temp = join(path, ".XXXXXX", 7);
  if (stat(path, &st) == 0) {
    mode = st.st_mode & 0777;
  } else {
    mode = umask(0);
    umask(mode);
    mode = 0666 & ~mode;
  }
  if ((fd = mkstemp(temp)) < 0 || !(f = fdopen(fd, "wb")))
    eprintf("%s:", temp);
  fwrite(a->thin ? THIN : MAGIC, 1, MAGIC_LEN, f);
  if (table) {
    const size_t *owner = (const size_t *)x.owners.data;

    header(f, w == 4 ? "/" : "/SYM64/", table, "0");
    put_be(f, x.n, w);
    for (size_t i = 0; i < x.n; ++i)
      put_be(f, a->v[owner[i]].at, w);
    if (x.names.len)
      fwrite(x.names.data, 1, x.names.len, f);
    if (x.names.len & 1)
      putc('\0', f);
  }
  if (longs.len) {
    header(f, "//", longs.len, NULL);
    fwrite(longs.data, 1, longs.len, f);
  }
  for (size_t i = 0; i < a->n; ++i) {
    const struct Member *m = &a->v[i];

    header(f, names[i], m->size, "644");
    if (!a->thin) {
      fwrite(m->data, 1, m->size, f);
      if (m->size & 1)
        putc('\n', f);
    }
  }
  if (ferror(f) || fchmod(fd, mode) < 0 || fclose(f) || rename(temp, path) < 0) {
    weprintf("%s:", path);
    unlink(temp);
    exit(1);
  }
}
