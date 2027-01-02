/* see license file for copyright and license details */
#ifndef REDLINE_H_
#define REDLINE_H_

#include <stddef.h>

struct redlineCompletions;

// adds the words that may replace line[start..pos], pos being where the cursor is, and returns
// start
typedef size_t redlineCompleter(const char *line, size_t pos, struct redlineCompletions *lc);

// whether there is a terminal to edit on: stdin, stderr (where the editing is drawn) and a TERM
// that takes it
int redlineUsable(void);

// one line, without its newline, good until the next call. NULL with errno 0 at the end of the
// input, EINTR after ^C or when the interrupt check says so (the cursor is then still on the line),
// and the failure otherwise
const char *redline(const char *prompt);

void redlineSetCompleter(redlineCompleter *);
void redlineAddCompletion(struct redlineCompletions *lc, const char *word);

// asked when a signal breaks the wait for a key: nonzero gives the line up
void redlineSetInterrupt(int (*)(void));

// -1 with errno set when the line cannot be kept
int redlineHistoryAdd(const char *line);
int redlineHistorySetMaxLen(int len);

// the line of index 0 (the oldest) to redlineHistoryLen() - 1, good until the history changes
const char *redlineHistoryGet(int idx);
int         redlineHistoryLen(void);

#endif /* REDLINE_H_ */
