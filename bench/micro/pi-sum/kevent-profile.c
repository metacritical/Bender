/* AI-authored macOS diagnostic: measure actual kevent calls in our own AOT
 * executable. Wall-stack sampling alone cannot say how long the calls took. */
#include <errno.h>
#include <inttypes.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/event.h>

static uint64_t calls, zero_timeout, ticks;

static int measured_kevent(int fd, const struct kevent *changes, int nchanges,
                           struct kevent *events, int nevents,
                           const struct timespec *timeout) {
    if (!pthread_main_np())
        return kevent(fd, changes, nchanges, events, nevents, timeout);
    uint64_t start = mach_absolute_time();
    int result = kevent(fd, changes, nchanges, events, nevents, timeout);
    int saved_errno = errno;
    ticks += mach_absolute_time() - start;
    calls++;
    if (timeout && !timeout->tv_sec && !timeout->tv_nsec) zero_timeout++;
    errno = saved_errno;
    return result;
}

__attribute__((used, section("__DATA,__interpose")))
static const struct {
    __typeof__(&kevent) replacement, original;
} hook = {measured_kevent, kevent};

__attribute__((destructor)) static void report(void) {
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    fprintf(stderr, "kevent %" PRIu64 " %" PRIu64 " %.9f\n",
            calls, zero_timeout, (double)ticks * scale.numer / scale.denom / 1e6);
}
