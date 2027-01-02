/* see LICENSE file for copyright and license details */

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fs.h"
#include "util.h"

static int   hflag = 0;
static uid_t uid   = -1;
static gid_t gid   = -1;
static int   ret   = 0;

static void
chownpwgr(int dirfd, const char *name, struct stat *st, void *data, struct recursor *r)
{
  int flags = 0;

  (void)data;

  if ((r->maxdepth == 0 && r->follow == 'P') || (r->follow == 'H' && r->depth)
      || (hflag && !(r->depth)))
    flags |= AT_SYMLINK_NOFOLLOW;

  if (fchownat(dirfd, name, uid, gid, flags) < 0) {
    weprintf("chown %s:", r->path);
    ret = 1;
  } else if (S_ISDIR(st->st_mode)) {
    recurse(dirfd, name, NULL, r);
  }
}

static void
usage(void)
{
  eprintf(
      "usage: %s [-h] [-R [-H | -L | -P]] owner[:[group]] file ...\n"
      "       %s [-h] [-R [-H | -L | -P]] :group file ...\n",
      argv0,
      argv0
  );
}

// ?man chown: change ownership
// ?man arguments: owner[:[group]] file ...
// ?man Change the user and group ownership of files and directories.
int
main(int argc, char *argv[])
{
  struct group   *gr;
  struct passwd  *pw;
  struct recursor r = {.fn = chownpwgr, .maxdepth = 1, .follow = 'P'};
  char           *owner, *group;

  ARGBEGIN
  {
    // ?man -h: Affect symbolic links instead of referenced files.
    case 'h':
      hflag = 1;
      break;
    // ?man -r: The same as -R.
    case 'r':
    // ?man -R: Change files and directories recursively.
    case 'R':
      r.maxdepth = 0;
      break;
    // ?man -H: With -R, follow a link given as an operand.
    case 'H':
    // ?man -L: With -R, follow every link to a directory.
    case 'L':
    // ?man -P: With -R, follow no link.
    case 'P':
      r.follow = ARGC();
      break;
    default:
      usage();
  }
  ARGEND

  if (argc < 2)
    usage();

  owner = argv[0];
  if ((group = strchr(owner, ':')))
    *group++ = '\0';

  if (owner && *owner) {
    errno = 0;
    pw    = getpwnam(owner);
    if (pw) {
      uid = pw->pw_uid;
    } else {
      // a database that cannot be read says nothing abt a number, which is the id itself
      if (errno && owner[strspn(owner, "0123456789")])
        eprintf("getpwnam %s:", owner);
      uid = estrtonum(owner, 0, UINT_MAX);
    }
  }
  if (group && *group) {
    errno = 0;
    gr    = getgrnam(group);
    if (gr) {
      gid = gr->gr_gid;
    } else {
      // a database that cannot be read says nothing abt a number, which is the id itself
      if (errno && group[strspn(group, "0123456789")])
        eprintf("getgrnam %s:", group);
      gid = estrtonum(group, 0, UINT_MAX);
    }
  }
  if (uid == (uid_t)-1 && gid == (gid_t)-1)
    usage();

  for (argc--, argv++; *argv; argc--, argv++)
    recurse(AT_FDCWD, *argv, NULL, &r);

  return ret || recurse_status;
}
