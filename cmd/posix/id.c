/* see LICENSE file for copyright and license details */

#if FEATURE_ID_GROUPLIST
#include "source.h"
#endif
#include <sys/types.h>

#include <ctype.h>
#include <errno.h>
#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "util.h"

static void groupid(struct passwd *pw);
static void user(struct passwd *pw);
static void userid(uid_t id);
static void usernam(const char *nam);

static int gflag = 0;
static int uflag = 0;
static int Gflag = 0;
static int nflag = 0;

/* the name of a group asked for by name, which one with none cannot give */
static const char *
group_name(gid_t gid)
{
  struct group *gr = getgrgid(gid);

  if (!gr)
    eprintf("group %u has no name\n", gid);
  return gr->gr_name;
}

/* the number of a group, and its name when it has one */
static void
put_group(gid_t gid)
{
  struct group *gr = getgrgid(gid);

  printf("%u", gid);
  if (gr)
    printf("(%s)", gr->gr_name);
}

static void
groupid(struct passwd *pw)
{
  gid_t gid, groups[NGROUPS_MAX];
  int   ngroups;
  int   i;

  ngroups = NGROUPS_MAX;
  getgrouplist(pw->pw_name, pw->pw_gid, groups, &ngroups);
  for (i = 0; i < ngroups; i++) {
    gid = groups[i];
    if (nflag)
      printf("%s", group_name(gid));
    else
      printf("%u", gid);

    if (i < ngroups - 1)
      putchar(' ');
  }
  putchar('\n');
}

static void
user(struct passwd *pw)
{
  gid_t gid, groups[NGROUPS_MAX];
  int   ngroups;
  int   i;

  if (uflag) {
    if (nflag)
      printf("%s\n", pw->pw_name);
    else
      printf("%u\n", pw->pw_uid);
    return;
  } else if (gflag) {
    if (nflag)
      printf("%s\n", group_name(pw->pw_gid));
    else
      printf("%u\n", pw->pw_gid);
    return;
  }

  printf("uid=%u(%s)", pw->pw_uid, pw->pw_name);
  printf(" gid=");
  put_group(pw->pw_gid);

  ngroups = NGROUPS_MAX;
  getgrouplist(pw->pw_name, pw->pw_gid, groups, &ngroups);
  for (i = 0; i < ngroups; i++) {
    gid = groups[i];
    printf("%s", !i ? " groups=" : ",");
    put_group(gid);
  }
  putchar('\n');
}

static void
usernam(const char *nam)
{
  struct passwd *pw;

  errno = 0;
  pw    = getpwnam(nam);
  if (!pw) {
    if (errno)
      eprintf("getpwnam %s:", nam);
    else
      eprintf("getpwnam %s: no such user\n", nam);
  }
  if (Gflag)
    groupid(pw);
  else
    user(pw);
}

static void
userid(uid_t id)
{
  struct passwd *pw;

  errno = 0;
  pw    = getpwuid(id);
  if (!pw) {
    if (errno)
      eprintf("getpwuid %d:", id);
    else
      eprintf("getpwuid %d: no such user\n", id);
  }
  if (Gflag)
    groupid(pw);
  else
    user(pw);
}

static void
usage(void)
{
  eprintf("usage: %s [-n] [-g | -u | -G] [user | uid]\n", argv0);
}

// ?man id: print user and group ids
// ?man arguments: user | uid
// ?man Display real and effective user and group identities.
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    // ?man -g: Print only the group id.
    case 'g':
      gflag = 1;
      break;
    // ?man -u: Print only the user id.
    case 'u':
      uflag = 1;
      break;
    // ?man -G: Print every group id.
    case 'G':
      Gflag = 1;
      break;
    // ?man -n: With -u, -g or -G, print names instead of numbers.
    case 'n':
      nflag = 1;
      break;
    default:
      usage();
  }
  ARGEND;

  /* ensure that only one of -g, -u, or -G was specified */
  if (gflag + uflag + Gflag > 1)
    usage();

  switch (argc) {
    case 0:
      /* a number alone needs no entry in the user database */
      if ((uflag || gflag) && !nflag)
        printf("%u\n", (unsigned)(uflag ? geteuid() : getegid()));
      else
        userid(getuid());
      break;
    case 1:
      /* user names cant begin [0-9] */
      if (isdigit(argv[0][0]))
        userid(estrtol(argv[0], 0));
      else
        usernam(argv[0]);
      break;
    default:
      usage();
  }

  return 0;
}
