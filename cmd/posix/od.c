/* see LICENSE file for copyright and license details */

#include "queue.h"
#include "util.h"

#include <ctype.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct type {
  unsigned char format;
  unsigned int  len;
  TAILQ_ENTRY(type) entry;
};

static TAILQ_HEAD(head, type) head = TAILQ_HEAD_INITIALIZER(head);
static unsigned char addr_format   = 'o';
static off_t         skip          = 0;
static off_t         max           = -1;
static size_t        linelen       = 1;
static int           big_endian;

static void
printaddress(off_t addr)
{
  char fmt[] = "%07j#";

  if (addr_format == 'n') {
    fputc(' ', stdout);
  } else {
    fmt[4] = addr_format;
    printf(fmt, (intmax_t)addr);
  }
}

static int
host_big_endian(void)
{
  return *(const uint16_t *)"\0\xff" == 0xff;
}

/* a floating point number of len bytes, which are in the order -E or -e said */
static void
printfloat(const unsigned char *s, size_t len)
{
  union {
    unsigned char b[sizeof(long double)];
    float         f;
    double        d;
    long double   l;
  } u = {0};
  size_t i;

  for (i = 0; i < len; i++)
    u.b[i] = s[big_endian == host_big_endian() ? i : len - 1 - i];
  if (len == sizeof(float))
    printf(" %15.8g", (double)u.f);
  else if (len == sizeof(double))
    printf(" %24.17g", u.d);
  else
    printf(" %29.21Lg", u.l);
}

static void
printchunk(const unsigned char *s, unsigned char format, size_t len)
{
  long long     res, basefac;
  size_t        i;
  char          fmt[] = " %#*ll#";
  unsigned char c;

  const char *namedict[] = {
      "nul", "soh", "stx", "etx", "eot", "enq", "ack", "bel", "bs",  "ht",  "nl",
      "vt",  "ff",  "cr",  "so",  "si",  "dle", "dc1", "dc2", "dc3", "dc4", "nak",
      "syn", "etb", "can", "em",  "sub", "esc", "fs",  "gs",  "rs",  "us",  "sp",
  };
  const char *escdict[] = {
      ['\0'] = "\\0",
      ['\a'] = "\\a",
      ['\b'] = "\\b",
      ['\t'] = "\\t",
      ['\n'] = "\\n",
      ['\v'] = "\\v",
      ['\f'] = "\\f",
      ['\r'] = "\\r",
  };

  switch (format) {
    case 'f':
      printfloat(s, len);
      break;
    case 'a':
      c = *s & ~128; /* clear high bit as required by standard */
      if (c < LEN(namedict) || c == 127) {
        printf(" %3s", (c == 127) ? "del" : namedict[c]);
      } else {
        printf(" %3c", c);
      }
      break;
    case 'c':
      if (strchr("\a\b\t\n\v\f\r\0", *s)) {
        printf(" %3s", escdict[*s]);
      } else if (!isprint(*s)) {
        printf(" %3o", *s);
      } else {
        printf(" %3c", *s);
      }
      break;
    default:
      if (big_endian) {
        for (res = 0, basefac = 1, i = len; i; i--) {
          res += s[i - 1] * basefac;
          basefac <<= 8;
        }
      } else {
        for (res = 0, basefac = 1, i = 0; i < len; i++) {
          res += s[i] * basefac;
          basefac <<= 8;
        }
      }
      /* x/o print a fixed-width, zero-padded field: 2 hex digits per
       * byte, or ceil(8*len/3) octal digits. d/u stay right-justified
       * with spaces at the older estimate, where an oversized width
       * only adds leading whitespace */
      fmt[2] = (format == 'x' || format == 'o') ? '0' : ' ';
      fmt[6] = format;
      switch (format) {
        case 'x':
          printf(fmt, (int)(2 * len), res);
          break;
        case 'o':
          printf(fmt, (int)((8 * len + 2) / 3), res);
          break;
        default:
          printf(fmt, (int)(3 * len + len - 1), res);
          break;
      }
  }
}

static void
printline(const unsigned char *line, size_t len, off_t addr)
{
  struct type   *t = NULL;
  size_t         i;
  int            first = 1;
  unsigned char *tmp;

  if (TAILQ_EMPTY(&head))
    goto once;
  TAILQ_FOREACH(t, &head, entry)
  {
  once:
    if (first) {
      printaddress(addr);
      first = 0;
    } else {
      printf("%*c", (addr_format == 'n') ? 1 : 7, ' ');
    }
    for (i = 0; i < len; i += MIN(len - i, t ? t->len : 4)) {
      if (len - i < (t ? t->len : 4)) {
        tmp = ecalloc(t ? t->len : 4, 1);
        memcpy(tmp, line + i, len - i);
        printchunk(tmp, t ? t->format : 'o', t ? t->len : 4);
        free(tmp);
      } else {
        printchunk(line + i, t ? t->format : 'o', t ? t->len : 4);
      }
    }
    fputc('\n', stdout);
    if (TAILQ_EMPTY(&head) || (!len && !first))
      break;
  }
}

static int
od(int fd, char *fname, int last)
{
  static unsigned char *line;
  static size_t         lineoff;
  static off_t          addr;
  unsigned char         buf[BUFSIZ];
  size_t                i, size = sizeof(buf);
  ssize_t               n;

  while (skip - addr > 0) {
    n = read(fd, buf, MIN((size_t)(skip - addr), sizeof(buf)));
    if (n < 0)
      weprintf("read %s:", fname);
    if (n <= 0)
      return n;
    addr += n;
  }
  if (!line)
    line = emalloc(linelen);

  for (;;) {
    if (max >= 0)
      size = MIN((size_t)(max - (addr - skip)), size);
    if ((n = read(fd, buf, size)) <= 0)
      break;
    for (i = 0; i < (size_t)n; i++, addr++) {
      line[lineoff++] = buf[i];
      if (lineoff == linelen) {
        printline(line, lineoff, addr - lineoff + 1);
        lineoff = 0;
      }
    }
  }
  if (n < 0) {
    weprintf("read %s:", fname);
    return n;
  }
  if (lineoff && last)
    printline(line, lineoff, addr - lineoff);
  /* the trailing all-data-consumed line exists to show the final
   * address (the file's total size); with -an there is no address to
   * show, so it degrades to a content-free, address-column-only blank
   * line nothing after it can use, unlike every other od */
  if (last && addr_format != 'n')
    printline((unsigned char *)"", 0, addr);
  return 0;
}

static int
lcm(unsigned int a, unsigned int b)
{
  unsigned int c, d, e;

  for (c = a, d = b; c;) {
    e = c;
    c = d % c;
    d = e;
  }

  return a / d * b;
}

static void
addtype(char format, int len)
{
  struct type *t;

  t         = emalloc(sizeof(*t));
  t->format = format;
  t->len    = len;
  TAILQ_INSERT_TAIL(&head, t, entry);
}

static void
usage(void)
{
  eprintf(
      "usage: %s [-bcdosvx] [-A addressformat] "
#if FEATURE_OD_ENDIAN
      "[-E | -e] "
#endif
      "[-j skip] [-N count] [-t outputformat] [file ...]\n",
      argv0
  );
}

// ?man od: dump files in formats
// ?man arguments: [file ...]
// ?man Od writes the bytes of the files, or of the standard input, as numbers or
// ?man characters, each line after the offset of its first byte. Without an option
// ?man for the type they are octal words of four bytes.
int
main(int argc, char *argv[])
{
  struct type *t;
  char        *s, *end;
  int          fd, ret = 0, len, fmt_char;

  big_endian = host_big_endian();

  ARGBEGIN
  {
    // ?man -A base: Write the offsets in decimal d, octal o or hexadecimal x, or not at all, n.
    case 'A':
      s = EARGF(usage());
      if (strlen(s) != 1 || !strchr("doxn", s[0]))
        usage();
      addr_format = s[0];
      break;
    // ?man -b: Octal bytes, as -t o1.
    case 'b':
      addtype('o', 1);
      break;
    // ?man -c: Characters and escapes, as -t c.
    case 'c':
      addtype('c', 1);
      break;
    // ?man -d: Unsigned decimal words of two bytes, as -t u2.
    case 'd':
      addtype('u', 2);
      break;
#if FEATURE_OD_ENDIAN
    // ?man -E: Read numbers with their highest byte first.
    case 'E':
    // ?man -e: Read numbers with their lowest byte first.
    case 'e':
      big_endian = (ARGC() == 'E');
      break;
#endif
    // ?man -j skip: Start after this many bytes.
    case 'j':
      if ((skip = parseoffset(EARGF(usage()))) < 0)
        usage();
      break;
    // ?man -N count: Read this many bytes only.
    case 'N':
      if ((max = parseoffset(EARGF(usage()))) < 0)
        usage();
      break;
    // ?man -o: Octal words of two bytes, as -t o2.
    case 'o':
      addtype('o', 2);
      break;
    // ?man -s: Signed decimal words of two bytes, as -t d2.
    case 's':
      addtype('d', 2);
      break;
    // ?man -t types: The types to write, each on its own line: a for named characters, c
    // ?man for characters and escapes, d, o, u and x for numbers, which the bytes of
    // ?man each or C, S, I or L may follow, and f for floating point numbers, which 4,
    // ?man 8, F, D or L may follow.
    case 't':
      s = EARGF(usage());
      for (; *s; s++) {
        switch (*s) {
          case 'a':
          case 'c':
            addtype(*s, 1);
            break;
          case 'f':
            if (isdigit((unsigned char)s[1])) {
              len = strtol(s + 1, &end, 10);
              s   = end - 1;
            } else if (s[1] == 'F') {
              len = sizeof(float);
              s++;
            } else if (s[1] == 'L') {
              len = sizeof(long double);
              s++;
            } else {
              len = sizeof(double);
              s += s[1] == 'D';
            }
            if (len != sizeof(float) && len != sizeof(double) && len != sizeof(long double))
              eprintf("no floating point number has %d bytes\n", len);
            addtype('f', len);
            break;
          case 'd':
          case 'o':
          case 'u':
          case 'x':
            fmt_char = *s;
            if (isdigit((unsigned char)*(s + 1))) {
              len = strtol(s + 1, &end, 10);
              s   = end - 1;
            } else {
              switch (*(s + 1)) {
                case 'C':
                  len = sizeof(char);
                  s++;
                  break;
                case 'S':
                  len = sizeof(short);
                  s++;
                  break;
                case 'I':
                  len = sizeof(int);
                  s++;
                  break;
                case 'L':
                  len = sizeof(long);
                  s++;
                  break;
                default:
                  len = sizeof(int);
              }
            }
            addtype(fmt_char, len);
            break;
          default:
            usage();
        }
      }
      break;
    // ?man -v: Write every line. Od always does.
    case 'v':
      /* always set, use uniq(1) to handle duplicate lines */
      break;
    // ?man -x: Hexadecimal words of two bytes, as -t x2.
    case 'x':
      addtype('x', 2);
      break;
    default:
      usage();
  }
  ARGEND

  /* line length is lcm of type lengths and >= 16 by doubling */
  TAILQ_FOREACH(t, &head, entry)
  linelen = lcm(linelen, t->len);
  if (TAILQ_EMPTY(&head))
    linelen = 16;
  while (linelen < 16)
    linelen *= 2;

  if (!argc) {
    if (od(0, "<stdin>", 1) < 0)
      ret = 1;
  } else {
    for (; *argv; argc--, argv++) {
      if (!strcmp(*argv, "-")) {
        *argv = "<stdin>";
        fd    = 0;
      } else if ((fd = open(*argv, O_RDONLY)) < 0) {
        weprintf("open %s:", *argv);
        ret = 1;
        continue;
      }
      if (od(fd, *argv, (!*(argv + 1))) < 0)
        ret = 1;
      if (fd != 0)
        close(fd);
    }
  }

  ret |= fshut(stdout, "<stdout>") | fshut(stderr, "<stderr>");

  return ret;
}
