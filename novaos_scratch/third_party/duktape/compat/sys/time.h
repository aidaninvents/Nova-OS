#ifndef _NOVA_DUK_SYS_TIME_H
#define _NOVA_DUK_SYS_TIME_H
#include "../time.h"
struct timeval { int64_t tv_sec; int64_t tv_usec; };
int gettimeofday(struct timeval *tv, void *tz);
#endif
