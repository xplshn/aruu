/* see LICENSE file for copyright and license details */

#include <sys/stat.h>

#include <limits.h>
#include <string.h>

#include "fs.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-afipTv] [--parents] [-R [-H | -L | -P]] source ... dest\n", argv0);
}

/* the path of src is made again under dir, with the directories that lead to it */
static void
copy_under(const char *src, const char *dir)
{
  struct stat st;
  const char *rel = src;
  char        to[PATH_MAX], *slash;

  /* a source that is not there leaves no directories behind */
  if (lstat(src, &st) < 0) {
    weprintf("stat %s:", src);
    cp_status = 1;
    return;
  }
  while (*rel == '/')
    rel++;
  if ((size_t)snprintf(to, sizeof(to), "%s/%s", dir, rel) >= sizeof(to))
    eprintf("%s/%s: path too long\n", dir, rel);
  slash  = strrchr(to, '/');
  *slash = '\0';
  if (mkdirp(to, 0777, 0777) < 0) {
    weprintf("mkdir %s:", to);
    cp_status = 1;
    return;
  }
  *slash = '/';
  fnck(src, to, cp, 0);
}

// ?man cp: copy files and directories
// ?man arguments: source ... dest
// ?man Copy files and directories to a destination.
int
main(int argc, char *argv[])
{
  struct stat st;
  int         asfile = 0, parents = 0, i;

  ARGBEGIN
  {
    // ?man -i: Prompt before overwriting existing files.
    case 'i':
      cp_iflag = 1;
      break;
    // ?man -a: The same as -dpR, for an archive copy.
    case 'a':
      cp_follow = 'P';
      cp_aflag = cp_pflag = cp_rflag = 1;
      break;
    // ?man -f: Force copy by removing existing destination files.
    case 'f':
      cp_fflag = 1;
      break;
    // ?man -p: Keep the times, owner and mode of the source.
    case 'p':
      cp_pflag = 1;
      break;
    // ?man -r: Copy directories recursively.
    case 'r':
    // ?man -R: Copy directories recursively.
    case 'R':
      cp_rflag = 1;
      break;
    // ?man -T: Dest is the file to write, even where a directory has its name.
    case 'T':
      asfile = 1;
      break;
    // ?man -v: Name each file as it is copied.
    case 'v':
      cp_vflag = 1;
      break;
    // ?man --parents: Under the destination directory, each source keeps its whole path.
    case '-':
      if (strcmp(argv[0], "-parents"))
        usage();
      parents = 1;
      brk_    = 1;
      break;
    // ?man -H: Follow a link given as an operand.
    case 'H':
    // ?man -L: Follow every link.
    case 'L':
    // ?man -P: Copy links as links.
    case 'P':
      cp_follow = ARGC();
      break;
    default:
      usage();
  }
  ARGEND

  if (argc < 2 || (asfile && (argc > 2 || parents)))
    usage();

  if (!cp_follow)
    cp_follow = cp_rflag ? 'P' : 'L';

  if (argc > 2 || parents) {
    if (stat(argv[argc - 1], &st) < 0)
      eprintf("stat %s:", argv[argc - 1]);
    if (!S_ISDIR(st.st_mode))
      eprintf("%s: not a directory\n", argv[argc - 1]);
  }
  if (parents) {
    for (i = 0; i < argc - 1; i++)
      copy_under(argv[i], argv[argc - 1]);
  } else if (asfile)
    fnck(argv[0], argv[1], cp, 0);
  else
    enmasse(argc, argv, cp);

  return fshut(stdout, "<stdout>") || cp_status;
}
