/* see LICENSE file for copyright and license details */
/* what the files of libmsg share: writing into a buffer as snprintf does */
#ifndef ARUU_MSG_INT_H
#define ARUU_MSG_INT_H

#include <stddef.h>

/* n bytes of s at at, as many as fit before the end; where the next go */
size_t msg_put(char *buf, size_t size, size_t at, const char *s, size_t n);
/* the zero byte after what was put; the length of the whole */
size_t msg_end(char *buf, size_t size, size_t at);

#endif
