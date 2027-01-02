/* see LICENSE file for copyright and license details */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "inflate.h"
#include "util.h"

static uint32_t crc32_table[256];

static void
crc32_init(void)
{
  uint32_t c;
  int      n, k;

  for (n = 0; n < 256; n++) {
    c = (uint32_t)n;
    for (k = 0; k < 8; k++)
      c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
    crc32_table[n] = c;
  }
}

static uint32_t
crc32_update(uint32_t crc, const unsigned char *buf, size_t len)
{
  crc = ~crc;
  while (len--)
    crc = crc32_table[(crc ^ *buf++) & 0xff] ^ (crc >> 8);
  return ~crc;
}

static uint32_t
get_le32(const unsigned char *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void
put_le32(unsigned char *p, uint32_t v)
{
  p[0] = v & 0xff;
  p[1] = (v >> 8) & 0xff;
  p[2] = (v >> 16) & 0xff;
  p[3] = (v >> 24) & 0xff;
}

/* FLG bits in the gzip header (rfc 1952) */
enum GzipFlag {
  GZ_FTEXT    = 1 << 0,
  GZ_FHCRC    = 1 << 1,
  GZ_FEXTRA   = 1 << 2,
  GZ_FNAME    = 1 << 3,
  GZ_FCOMMENT = 1 << 4,
};

static unsigned char *
read_all(FILE *fp, size_t *len)
{
  unsigned char *buf;
  size_t         cap, n;
  ssize_t        r;

  cap = 1 << 16;
  buf = emalloc(cap);
  n   = 0;
  for (;;) {
    if (n == cap) {
      cap *= 2;
      buf = erealloc(buf, cap);
    }
    r = fread(buf + n, 1, cap - n, fp);
    if (r <= 0)
      break;
    n += (size_t)r;
  }
  if (ferror(fp))
    eprintf("read:");
  *len = n;
  return buf;
}

/* decodes one gzip member; multi-member streams are not supported */
static void
gunzip(const unsigned char *in, size_t inlen, FILE *out)
{
  size_t         pos, hdr;
  unsigned       flg;
  unsigned char *dest;
  unsigned long  destlen, srclen;
  uint32_t       want_crc, want_isize, got_crc;
  int            err;

  if (inlen < 18 || in[0] != 0x1f || in[1] != 0x8b)
    eprintf("gzip: not in gzip format\n");
  if (in[2] != 8)
    eprintf("gzip: unsupported compression method\n");

  flg = in[3];
  pos = 10;

  if (flg & GZ_FEXTRA) {
    unsigned xlen;
    if (pos + 2 > inlen)
      eprintf("gzip: truncated header\n");
    xlen = in[pos] | (in[pos + 1] << 8);
    pos += 2 + xlen;
  }
  if (flg & GZ_FNAME) {
    while (pos < inlen && in[pos] != '\0')
      pos++;
    pos++;
  }
  if (flg & GZ_FCOMMENT) {
    while (pos < inlen && in[pos] != '\0')
      pos++;
    pos++;
  }
  if (flg & GZ_FHCRC)
    pos += 2;
  if (pos + 8 > inlen)
    eprintf("gzip: truncated header\n");

  hdr = pos;

  /* first pass just measures destlen, second pass does the real decode */
  destlen = 0;
  srclen  = (unsigned long)(inlen - hdr - 8);
  err     = inflate_raw(NULL, &destlen, in + hdr, &srclen);
  if (err != 0)
    eprintf("gzip: corrupt compressed data\n");

  dest    = emalloc(destlen ? destlen : 1);
  srclen  = (unsigned long)(inlen - hdr - 8);
  destlen = destlen ? destlen : 1;
  err     = inflate_raw(dest, &destlen, in + hdr, &srclen);
  if (err != 0)
    eprintf("gzip: corrupt compressed data\n");

  want_crc   = get_le32(in + hdr + srclen);
  want_isize = get_le32(in + hdr + srclen + 4);
  got_crc    = crc32_update(0, dest, destlen);
  if (got_crc != want_crc)
    eprintf("gzip: crc mismatch\n");
  if ((uint32_t)destlen != want_isize)
    eprintf("gzip: size mismatch\n");

  if (fwrite(dest, 1, destlen, out) != destlen)
    eprintf("write:");
  free(dest);
}

/* stored (uncompressed) deflate blocks: no compression, always valid */
static void
gzip_write_stored(const unsigned char *in, size_t len, FILE *out)
{
  unsigned char hdr[5];
  size_t        chunk;
  int           last;

  if (len == 0) {
    hdr[0] = 1;
    hdr[1] = hdr[2] = hdr[3] = hdr[4] = 0;
    if (fwrite(hdr, 1, 5, out) != 5)
      eprintf("write:");
    return;
  }

  while (len > 0) {
    chunk = len > 65535 ? 65535 : len;
    last  = chunk == len;

    hdr[0] = last ? 1 : 0;
    hdr[1] = chunk & 0xff;
    hdr[2] = (chunk >> 8) & 0xff;
    hdr[3] = (~chunk) & 0xff;
    hdr[4] = ((~chunk) >> 8) & 0xff;

    if (fwrite(hdr, 1, 5, out) != 5 || fwrite(in, 1, chunk, out) != chunk)
      eprintf("write:");

    in += chunk;
    len -= chunk;
  }
}

static void
gzip_compress(const unsigned char *in, size_t len, const char *name, FILE *out)
{
  unsigned char hdr[10];
  unsigned char trl[8];
  uint32_t      crc;

  hdr[0] = 0x1f;
  hdr[1] = 0x8b;
  hdr[2] = 8;
  hdr[3] = name ? GZ_FNAME : 0;
  put_le32(hdr + 4, 0);
  hdr[8] = 0;
  hdr[9] = 255;
  if (fwrite(hdr, 1, 10, out) != 10)
    eprintf("write:");
  if (name && (fwrite(name, 1, strlen(name) + 1, out) != strlen(name) + 1))
    eprintf("write:");

  gzip_write_stored(in, len, out);

  crc = crc32_update(0, in, len);
  put_le32(trl, crc);
  put_le32(trl + 4, (uint32_t)len);
  if (fwrite(trl, 1, 8, out) != 8)
    eprintf("write:");
}

static char *
strip_gz_suffix(const char *name)
{
  size_t n = strlen(name);
  if (n > 3 && strcmp(name + n - 3, ".gz") == 0)
    return estrndup(name, n - 3);
  return NULL;
}

static void
usage(void)
{
  eprintf("usage: %s [-cdfkn] [-1..-9] [file ...]\n", argv0);
}

// gzip's long names, which scripts and build systems write, as the letters
// they stand for
static void
short_names(int argc, char *argv[])
{
  static const struct {
    const char *name, *letter;
  } names[] = {
      {"--stdout", "-c"},
      {"--to-stdout", "-c"},
      {"--decompress", "-d"},
      {"--uncompress", "-d"},
      {"--force", "-f"},
      {"--keep", "-k"},
      {"--no-name", "-n"},
      {"--fast", "-1"},
      {"--best", "-9"},
  };
  int    i;
  size_t j;

  for (i = 1; i < argc && argv[i][0] == '-' && strcmp(argv[i], "--") != 0; i++)
    for (j = 0; j < LEN(names); j++)
      if (!strcmp(argv[i], names[j].name))
        argv[i] = (char *)names[j].letter;
}

// ?man gzip: compress or decompress files
// ?man arguments: [file ...]
// ?man With no files, reads standard input and writes standard output
// ?man compressing replaces each file with file.gz; decompressing
// ?man reverses that. Only single-member gzip streams are read back. The
// ?man long names of other gzips are taken for their letters: --stdout and
// ?man its alias --to-stdout, --decompress and its alias --uncompress,
// ?man then --force, --keep, --no-name, --fast and --best.
int
main(int argc, char *argv[])
{
  int  dflag = 0, cflag = 0, fflag = 0, kflag = 0, nflag = 0;
  int  i;
  char outname[4096];

  short_names(argc, argv);
  ARGBEGIN
  {
    // ?man -c: Write to standard output, keep the input file.
    case 'c':
      cflag = 1;
      break;
    // ?man -d: Decompress instead of compress.
    case 'd':
      dflag = 1;
      break;
    // ?man -f: Accepted for compatibility, no effect.
    case 'f':
      fflag = 1;
      break;
    // ?man -k: Keep the input file instead of removing it.
    case 'k':
      kflag = 1;
      break;
    // ?man -n: Omit the original file name from the header.
    case 'n':
      nflag = 1;
      break;
    // ?man -num: -1 to -9 are accepted for compatibility, no effect (stored blocks only).
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
      break;
    default:
      usage();
  }
  ARGEND

      (void)
  fflag;
  crc32_init();

  if (argc == 0) {
    unsigned char *buf;
    size_t         len;

    buf = read_all(stdin, &len);
    if (dflag)
      gunzip(buf, len, stdout);
    else
      gzip_compress(buf, len, NULL, stdout);
    free(buf);
    return 0;
  }

  for (i = 0; i < argc; i++) {
    FILE          *fp;
    unsigned char *buf;
    size_t         len;
    char          *stripped;

    fp = fopen(argv[i], "rb");
    if (!fp) {
      weprintf("open %s:", argv[i]);
      continue;
    }
    buf = read_all(fp, &len);
    fclose(fp);

    if (dflag) {
      if (cflag) {
        gunzip(buf, len, stdout);
      } else {
        stripped = strip_gz_suffix(argv[i]);
        if (!stripped)
          eprintf("gzip: %s: unknown suffix, ignored\n", argv[i]);
        strlcpy(outname, stripped, sizeof(outname));
        free(stripped);

        fp = fopen(outname, "wb");
        if (!fp)
          eprintf("open %s:", outname);
        gunzip(buf, len, fp);
        if (fclose(fp))
          eprintf("close %s:", outname);
        if (!kflag && unlink(argv[i]) < 0)
          weprintf("unlink %s:", argv[i]);
      }
    } else {
      if (cflag) {
        gzip_compress(buf, len, NULL, stdout);
      } else {
        strlcpy(outname, argv[i], sizeof(outname));
        strlcat(outname, ".gz", sizeof(outname));

        fp = fopen(outname, "wb");
        if (!fp)
          eprintf("open %s:", outname);
        gzip_compress(buf, len, nflag ? NULL : argv[i], fp);
        if (fclose(fp))
          eprintf("close %s:", outname);
        if (!kflag && unlink(argv[i]) < 0)
          weprintf("unlink %s:", argv[i]);
      }
    }

    free(buf);
  }

  return 0;
}
