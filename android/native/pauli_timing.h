#ifndef PAULI_TIMING_H
#define PAULI_TIMING_H

#include <stdint.h>

#ifdef __ANDROID__
#include <time.h>

/* Android motion event timestamps use the same monotonic clock. */
static inline int64_t pauli_now_ns(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return (int64_t)now.tv_sec * 1000000000LL + now.tv_nsec;
}
#endif

#endif
