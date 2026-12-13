/* see LICENSE file for copyright and license details */
/* the editing of colon files that the account backends share */
#ifndef ARUU_ACCOUNTS_FILE_H
#define ARUU_ACCOUNTS_FILE_H

#include <stddef.h>

#define LINE_MAX_ACCT 4096
/* the ids people are given; below are the system's */
#define UID_FIRST 1000
#define UID_LAST  60000

/* what a line becomes: NULL drops it, the line itself keeps it, else the
 * new text, written into buf */
typedef const char *edit_fn(const char *line, char *buf, size_t n, void *arg);

struct membership {
  const char *group, *name;
  int         in;
};

int         acct_rewrite(const char *path, edit_fn *fn, void *arg, const char *add);
int         acct_has(const char *path, const char *name);
long        acct_free_id(void);
const char *acct_drop(const char *line, char *buf, size_t n, void *arg);
const char *acct_members(const char *line, char *buf, size_t n, void *arg);

#endif
