#ifndef _NOVA_QJS_TIME_H
#define _NOVA_QJS_TIME_H
#include "../duktape/compat/time.h"
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
#ifndef CLOCK_REALTIME
#define CLOCK_REALTIME 0
#endif
struct timespec {
    time_t  tv_sec;
    int64_t tv_nsec;
};
int clock_gettime(int clk_id, struct timespec *tp);
#endif
