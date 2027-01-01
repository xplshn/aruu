/* see license file for copyright and license details */

// built without FEATURE_HISTEDIT: no line is edited and no history is kept

#include "lineedit.h"

#include <errno.h>
#include <stddef.h>

int sh_history_enabled;

void
histedit(void)
{
}

void
sethistsize(const char *s)
{
  (void)s;
}

void
histload(void)
{
}

void
histrecord(const char *line)
{
  (void)line;
}

int
editable(void)
{
  return 0;
}

const char *
editline(const char *prompt)
{
  (void)prompt;
  errno = ENOTTY;
  return NULL;
}
