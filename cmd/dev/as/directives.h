/* what statement.c passes on once labels, conditionals and macros are done */

#ifndef AS_DIRECTIVES_H
#define AS_DIRECTIVES_H

struct Name;

void directive(const struct Name *, const char *);
void instruction(const char *);
void conditionals_end(void);
/* sections are named as the object format names them */
void directives_start(int macho);
void directives_end(void);

#endif /* AS_DIRECTIVES_H */
