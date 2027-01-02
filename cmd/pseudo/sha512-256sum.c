/* see LICENSE file for copyright and license details */

#include <stdint.h>
#include <stdio.h>

#include "crypt.h"
#include "sha512-256.h"
#include "util.h"

static struct sha512_256 s;
struct crypt_ops         sha512_256_ops = {
    sha512_256_init,
    sha512_256_update,
    sha512_256_sum,
    &s,
};

static void
usage(void)
{
  eprintf("usage: %s [-c] [file ...]\n", argv0);
}

// ?man sha512-256sum: compute sha512/256 checksums
// ?man arguments: file ...
// ?man Compute and check sha512/256 message digests.
int
main(int argc, char *argv[])
{
  int     ret = 0, (*cryptfunc)(int, char **, struct crypt_ops *, uint8_t *, size_t) = cryptmain;
  uint8_t md[SHA512_256_DIGEST_LENGTH];

  ARGBEGIN
  {
    // ?man -b: Accepted; files are read as they are.
    case 'b':
    // ?man -t: Accepted; files are read as they are.
    case 't':
      /* ignore */
      break;
    // ?man -c: Check the files against the sums listed.
    case 'c':
      cryptfunc = cryptcheck;
      break;
    default:
      usage();
  }
  ARGEND

  ret |= cryptfunc(argc, argv, &sha512_256_ops, md, sizeof(md));
  ret |= fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");

  return ret;
}
