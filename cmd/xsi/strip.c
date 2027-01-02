/* see LICENSE file for copyright and license details */

#include <elf.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "util.h"

/* a section header of either class */
struct sec {
  uint64_t name, type, flags, addr, off, size, link, info, align, entsize;
};

static int status;

static void
usage(void)
{
  eprintf("usage: %s file ...\n", argv0);
}

#define GET(S, p, s)                                                                               \
  do {                                                                                             \
    S h;                                                                                           \
    memcpy(&h, p, sizeof(h));                                                                      \
    (s)->name = h.sh_name, (s)->type = h.sh_type, (s)->flags = h.sh_flags;                         \
    (s)->addr = h.sh_addr, (s)->off = h.sh_offset, (s)->size = h.sh_size;                          \
    (s)->link = h.sh_link, (s)->info = h.sh_info, (s)->align = h.sh_addralign;                     \
    (s)->entsize = h.sh_entsize;                                                                   \
  } while (0)

#define PUT(S, p, s)                                                                               \
  do {                                                                                             \
    S h;                                                                                           \
    h.sh_name = (s)->name, h.sh_type = (s)->type, h.sh_flags = (s)->flags;                         \
    h.sh_addr = (s)->addr, h.sh_offset = (s)->off, h.sh_size = (s)->size;                          \
    h.sh_link = (s)->link, h.sh_info = (s)->info, h.sh_addralign = (s)->align;                     \
    h.sh_entsize = (s)->entsize;                                                                   \
    memcpy(p, &h, sizeof(h));                                                                      \
  } while (0)

static int
inside(uint64_t off, uint64_t len, size_t size)
{
  return off <= size && len <= size - off;
}

/* the image of an executable or shared object without what is not loaded: the bytes the program
 * headers and the loaded sections cover, then their names and headers again. the new size, 0 when
 * there is nothing to drop, -1 said on stderr */
static ssize_t
strip(const char *path, unsigned char *in, size_t size, unsigned char **result)
{
  union {
    Elf32_Ehdr e32;
    Elf64_Ehdr e64;
  } eh;
  int            wide, i, nsec, kept, strx, *map;
  uint64_t       phoff, shoff, end, phnum, phent, shent, names_len = 1, names_at = 0, at;
  struct sec    *s, str;
  unsigned char *out;
  char          *names;
  const char    *strtab;

  if (size < EI_NIDENT || memcmp(in, ELFMAG, SELFMAG))
    goto bad;
  wide = in[EI_CLASS] == ELFCLASS64;
  /* headers are read as they lie, so only the byte order of this machine */
  if (in[EI_DATA] != (*(const uint16_t *)"\1\0" == 1 ? ELFDATA2LSB : ELFDATA2MSB)
      || size < (wide ? sizeof(eh.e64) : sizeof(eh.e32)))
    goto bad;
  memcpy(&eh, in, wide ? sizeof(eh.e64) : sizeof(eh.e32));
#define E(f) (wide ? (uint64_t)eh.e64.f : (uint64_t)eh.e32.f)
  if (E(e_type) != ET_EXEC && E(e_type) != ET_DYN) {
    weprintf("%s: only executables and shared objects are stripped\n", path);
    return -1;
  }
  phoff = E(e_phoff), phnum = E(e_phnum), phent = E(e_phentsize);
  shoff = E(e_shoff), shent = E(e_shentsize), nsec = (int)E(e_shnum), strx = (int)E(e_shstrndx);
  if (!nsec)
    return 0;
  if (shent != (wide ? sizeof(Elf64_Shdr) : sizeof(Elf32_Shdr))
      || phent != (wide ? sizeof(Elf64_Phdr) : sizeof(Elf32_Phdr)) || strx >= nsec
      || !inside(shoff, (uint64_t)nsec * shent, size) || !inside(phoff, phnum * phent, size))
    goto bad;

  s = ecalloc((size_t)nsec, sizeof(*s));
  for (i = 0; i < nsec; i++) {
    if (wide)
      GET(Elf64_Shdr, in + shoff + (uint64_t)i * shent, &s[i]);
    else
      GET(Elf32_Shdr, in + shoff + (uint64_t)i * shent, &s[i]);
  }
  if (!inside(s[strx].off, s[strx].size, size) || !s[strx].size
      || in[s[strx].off + s[strx].size - 1])
    goto bad_sections;
  strtab = (const char *)in + s[strx].off;

  end = phoff + phnum * phent;
  if (end < (wide ? sizeof(eh.e64) : sizeof(eh.e32)))
    end = wide ? sizeof(eh.e64) : sizeof(eh.e32);
  for (i = 0; (uint64_t)i < phnum; i++) {
    uint64_t off, len;

    if (wide) {
      Elf64_Phdr p;
      memcpy(&p, in + phoff + (uint64_t)i * phent, sizeof(p));
      off = p.p_offset, len = p.p_filesz;
    } else {
      Elf32_Phdr p;
      memcpy(&p, in + phoff + (uint64_t)i * phent, sizeof(p));
      off = p.p_offset, len = p.p_filesz;
    }
    if (!inside(off, len, size))
      goto bad_sections;
    if (off + len > end)
      end = off + len;
  }

  /* section 0, the loaded ones, and the names */
  map  = ecalloc((size_t)nsec, sizeof(*map));
  kept = 1;
  for (i = 1; i < nsec; i++) {
    if (!(s[i].flags & SHF_ALLOC) && i != strx)
      continue;
    if (s[i].name >= s[strx].size
        || (s[i].type != SHT_NOBITS && !inside(s[i].off, s[i].size, size))) {
      free(map);
      goto bad_sections;
    }
    map[i] = kept++;
    names_len += strlen(strtab + s[i].name) + 1;
    if (i != strx && s[i].type != SHT_NOBITS && s[i].off + s[i].size > end)
      end = s[i].off + s[i].size;
  }
  if (kept == nsec) {
    free(map);
    free(s);
    return 0;
  }

  at    = (end + names_len + 7) & ~(uint64_t)7;
  out   = ecalloc(1, (size_t)(at + (uint64_t)kept * shent));
  names = (char *)out + end;
  memcpy(out, in, (size_t)end);
  memset(names, 0, (size_t)names_len);
  str = s[0];
  if (wide)
    PUT(Elf64_Shdr, out + at, &str);
  else
    PUT(Elf32_Shdr, out + at, &str);
  names_len = 1;
  for (i = 1; i < nsec; i++) {
    size_t len;

    if (!map[i])
      continue;
    str = s[i];
    len = strlen(strtab + str.name) + 1;
    memcpy(names + names_len, strtab + str.name, len);
    str.name = names_len;
    if (i == strx)
      names_at = names_len;
    names_len += len;
    /* a link or info that names a dropped section names none */
    str.link = str.link < (uint64_t)nsec ? (uint64_t)map[str.link] : 0;
    if (str.type == SHT_REL || str.type == SHT_RELA || (str.flags & SHF_INFO_LINK))
      str.info = str.info < (uint64_t)nsec ? (uint64_t)map[str.info] : 0;
    if (wide)
      PUT(Elf64_Shdr, out + at + (uint64_t)map[i] * shent, &str);
    else
      PUT(Elf32_Shdr, out + at + (uint64_t)map[i] * shent, &str);
  }
  str      = s[strx];
  str.name = names_at;
  str.off  = end;
  str.size = names_len;
  str.link = 0;
  if (wide)
    PUT(Elf64_Shdr, out + at + (uint64_t)map[strx] * shent, &str);
  else
    PUT(Elf32_Shdr, out + at + (uint64_t)map[strx] * shent, &str);

  if (wide) {
    eh.e64.e_shoff = at, eh.e64.e_shnum = (Elf64_Half)kept,
    eh.e64.e_shstrndx = (Elf64_Half)map[strx];
    memcpy(out, &eh, sizeof(eh.e64));
  } else {
    eh.e32.e_shoff = (Elf32_Off)at, eh.e32.e_shnum = (Elf32_Half)kept;
    eh.e32.e_shstrndx = (Elf32_Half)map[strx];
    memcpy(out, &eh, sizeof(eh.e32));
  }
  at += (uint64_t)kept * shent;
  free(map);
  free(s);
  *result = out;
  return (ssize_t)at;
#undef E

bad_sections:
  free(s);
bad:
  weprintf("%s: not an ELF file of this byte order, or a damaged one\n", path);
  return -1;
}

/* path replaced by a file beside it of the same mode */
static int
replace(const char *path, mode_t mode, const unsigned char *data, size_t n)
{
  char tmp[PATH_MAX];
  int  fd;

  if (snprintf(tmp, sizeof(tmp), "%s.XXXXXX", path) >= (int)sizeof(tmp)) {
    weprintf("%s: name too long\n", path);
    return -1;
  }
  if ((fd = mkstemp(tmp)) < 0) {
    weprintf("mkstemp %s:", tmp);
    return -1;
  }
  if (writeall(fd, data, n) < 0 || fchmod(fd, mode) < 0 || close(fd) < 0 || rename(tmp, path) < 0) {
    weprintf("%s:", path);
    unlink(tmp);
    return -1;
  }
  return 0;
}

static void
one(const char *path)
{
  unsigned char *in, *out = NULL;
  struct stat    st;
  ssize_t        n;
  size_t         got = 0;
  int            fd;

  if ((fd = open(path, O_RDONLY)) < 0 || fstat(fd, &st) < 0) {
    weprintf("%s:", path);
    status = 1;
    if (fd >= 0)
      close(fd);
    return;
  }
  in = emalloc((size_t)st.st_size + 1);
  while (got < (size_t)st.st_size && (n = read(fd, in + got, (size_t)st.st_size - got)) > 0)
    got += (size_t)n;
  close(fd);
  if (got != (size_t)st.st_size) {
    weprintf("read %s:", path);
    status = 1;
  } else if ((n = strip(path, in, got, &out)) < 0
             || (n > 0 && replace(path, st.st_mode & 07777, out, (size_t)n) < 0)) {
    status = 1;
  }
  free(in);
  free(out);
}

// ?man strip: remove symbols from executables
// ?man arguments: file ...
// ?man Remove the symbol table, debugging data and whatever else of an ELF executable or
// ?man shared object is not loaded to run it.
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND

  if (!argc)
    usage();
  for (; *argv; argv++)
    one(*argv);
  return status;
}
