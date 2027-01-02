/* see LICENSE file for copyright and license details */
#ifndef ARUU_RTC_H
#define ARUU_RTC_H

#include <time.h>

/* a backend per kernel: the clock of the machine, which is kept in utc. dev is the node asked for,
 * null for the one of the kernel. 0, or -1 with errno */
int rtc_read(const char *dev, struct tm *utc);
/* the system time written to it */
int rtc_store(const char *dev);
/* the node that a null dev stands for, to name it in a message */
const char *rtc_node(void);

#endif
