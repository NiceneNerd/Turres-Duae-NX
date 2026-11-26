/* Logging to stderr (on the Switch a file on the SD card, fully buffered: platform_switch.c).
 * The buffer is flushed at most once a second, on fatal errors and at exit: flushing every line
 * to the SD card made bursts of log lines (a save logged per card command) freeze the game. */
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"

static _Atomic uint64_t g_last_flush;
static _Atomic int g_sync = -1;  /* SR_LOGSYNC: flush every line (finding where a hang stops) */

/* SR_LOGPROF=1: measure the cost of the buffered log separately from game and decoder work.
 * `append` covers formatting and any write that fills the stdio buffer; `flush` covers the
 * explicit fflush that puts the buffered bytes on the SD card. The counters are optional: with
 * the switch off rt_log keeps its original path apart from one cached flag check. */
static _Atomic int g_log_prof_state;
typedef struct {
    uint64_t calls;
    uint64_t append_ns;
    uint64_t flush_ns;
    uint64_t max_append_ns;
    uint64_t max_flush_ns;
} LogProfCounters;
static LogProfCounters g_log_prof;
static atomic_flag g_log_prof_writer = ATOMIC_FLAG_INIT;
static _Thread_local int g_log_prof_suppressed;

static int log_prof_on(void) {
    return atomic_load_explicit(&g_log_prof_state, memory_order_relaxed);
}

void rt_log_prof_init(void) {
    const char* e = getenv("SR_LOGPROF");
    int state = e && e[0] && strcmp(e, "0") != 0;
    atomic_store_explicit(&g_log_prof_state, state, memory_order_relaxed);
}

static void log_prof_writer_lock(void) {
    while (atomic_flag_test_and_set_explicit(&g_log_prof_writer, memory_order_acquire)) { }
}

static void log_prof_writer_unlock(void) {
    atomic_flag_clear_explicit(&g_log_prof_writer, memory_order_release);
}

void rt_log_prof_pause(int paused) {
    g_log_prof_suppressed = paused != 0;
}

static void log_flush(void) {
    if (!log_prof_on()) {
        fflush(stderr);
        return;
    }
    if (g_log_prof_suppressed) {
        fflush(stderr);
        return;
    }
    uint64_t t0 = platform_now_ns();
    fflush(stderr);
    uint64_t elapsed = platform_now_ns() - t0;
    log_prof_writer_lock();
    g_log_prof.flush_ns += elapsed;
    if (elapsed > g_log_prof.max_flush_ns) g_log_prof.max_flush_ns = elapsed;
    log_prof_writer_unlock();
}

void rt_log_prof_stats(LogProfStats* out, int reset) {
    log_prof_writer_lock();
    out->calls = g_log_prof.calls;
    out->append_ns = g_log_prof.append_ns;
    out->flush_ns = g_log_prof.flush_ns;
    out->max_append_ns = g_log_prof.max_append_ns;
    out->max_flush_ns = g_log_prof.max_flush_ns;
    if (reset) {
        g_log_prof.calls = 0;
        g_log_prof.append_ns = 0;
        g_log_prof.flush_ns = 0;
        g_log_prof.max_append_ns = 0;
        g_log_prof.max_flush_ns = 0;
    }
    log_prof_writer_unlock();
}

void rt_log_sync(void) {
    atomic_store_explicit(&g_sync, 1, memory_order_relaxed);
    log_flush();
}

#ifdef __ANDROID__
#include <android/log.h>
#endif

void rt_log(const char* fmt, ...) {
    int prof = log_prof_on() && !g_log_prof_suppressed;
    uint64_t t0 = prof ? platform_now_ns() : 0;
    va_list ap;
    va_start(ap, fmt);
#ifdef __ANDROID__
    {   /* also to logcat (tag "twotowers"): adb logcat follows the game live */
        char buf[1024];
        va_list ap2;
        va_copy(ap2, ap);
        vsnprintf(buf, sizeof buf, fmt, ap2);
        va_end(ap2);
        __android_log_write(ANDROID_LOG_INFO, "twotowers", buf);
    }
#elif defined(SR_IOS)
    {   /* stderr is the log file in Documents (platform_host.c); stdout reaches the Mac live
         * (tools/ios_run.py run: devicectl --console); flushed with the log below */
        va_list ap2;
        va_copy(ap2, ap);
        vfprintf(stdout, fmt, ap2);
        va_end(ap2);
        fputc('\n', stdout);
    }
#endif
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    uint64_t t1 = prof ? platform_now_ns() : 0;
    int sync = atomic_load_explicit(&g_sync, memory_order_relaxed);
    if (sync < 0) {
        sync = getenv("SR_LOGSYNC") != NULL;
        atomic_store_explicit(&g_sync, sync, memory_order_relaxed);
    }
    uint64_t now = rt_ticks();
    if (sync || now - atomic_load(&g_last_flush) >= 40500000ull) {
        atomic_store(&g_last_flush, now);
        log_flush();
#ifdef SR_IOS
        fflush(stdout);
#endif
    }
    if (prof) {
        uint64_t elapsed = t1 - t0;
        log_prof_writer_lock();
        g_log_prof.append_ns += elapsed;
        g_log_prof.calls++;
        if (elapsed > g_log_prof.max_append_ns) g_log_prof.max_append_ns = elapsed;
        log_prof_writer_unlock();
    }
}

_Noreturn void rt_fatal(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
#ifdef __ANDROID__
    {
        char buf[1024];
        va_list ap2;
        va_copy(ap2, ap);
        vsnprintf(buf, sizeof buf, fmt, ap2);
        va_end(ap2);
        __android_log_print(ANDROID_LOG_FATAL, "twotowers", "FATAL: %s", buf);
    }
#endif
#ifdef SR_IOS
    {
        va_list ap2;
        va_copy(ap2, ap);
        fputs("FATAL: ", stdout);
        vfprintf(stdout, fmt, ap2);
        va_end(ap2);
        fputc('\n', stdout);
        fflush(stdout);
    }
#endif
    fputs("FATAL: ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    log_flush();
    abort();
}
