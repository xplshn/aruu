/* see license file for copyright and license details */
#ifndef LINEEDIT_H_
#define LINEEDIT_H_

// the shell side of line editing and history: lineedit_histedit.c where FEATURE_HISTEDIT is on, and
// lineedit_other.c says there is none

extern int sh_history_enabled; // what is typed is kept in the history

void histedit(void); // the options changed
void sethistsize(const char *s);
void histload(void);
void histrecord(const char *line);

int         editable(void);                 // whether a line can be edited on stdin now
const char *editline(const char *prompt); // as redline

#endif /* LINEEDIT_H_ */
