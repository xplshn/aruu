/* a source which uses all that mkman reads (run.sh) */
#include <stdio.h>

// ?man messages: tool_man.msg
// ?man tool(8): @tool_man_summary
// ?man arguments: [file ...]
// ?man Tool shows what mkman makes of `-x`, `/etc/tool`, `ls(1)` and _words_.
// ?man
// ?man @tool_man_second
// ?man
// ?man label
// ?man : What the label means.
// ?man
// ?man code: #answer
// ?man decl: #greet
// ?man image: shot.png What the window looks like.
// ?man ### A part
// ?man It is part of the description. A type such as __int128 keeps its name.
// ?man ## EXAMPLES
// ?man code: #example
// ?man ## SEE ALSO
// ?man cat(1), ar(1)
// ?man ## STANDARDS
// ?man ### POSIX.1-2008
// ?man [x] Do this.
// ?man [if FEATURE_ON] Do what the configuration turns on.
// ?man [if FEATURE_OFF] Do what the configuration turns off.
// ?man ## HISTORY
// ?man Tool was written for the tests.

// the answer to everything
#define ANSWER 42
// ?snip answer
static const int answer = ANSWER;
// ?snip

// ?snip example
// tool -n 2 a b
// ?snip

// says hello to whom it is told
static void
greet(const char *whom)
{
  printf("hello %s\n", whom);
}

int
main(int argc, char *argv[])
{
  int n = 0;

  ARGBEGIN
  {
    // ?man -n num: Do it num times.
    case 'n':
      n = (int)estrtonum(EARGF(usage()), 0, 9);
      break;
    // ?man -v: Say what is done.
    // ?man It is said on the standard error.
    case 'v':
      n++;
      break;
    case 'q':
      break;
#if FEATURE_OFF
    // ?man -z: Not built, so not in the page.
    case 'z':
      break;
#endif
    default:
      usage();
  }
  ARGEND
  greet(argc ? argv[0] : "you");
  return n > answer;
}
