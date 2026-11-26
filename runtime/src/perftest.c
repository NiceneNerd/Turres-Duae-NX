/* SR_PERFTEST=1: a fixed, repeatable performance run (PC or Switch, env.txt), no save
 * needed (main.c starts a fresh in-memory card) and no controllers unless SR_INPUT scripts them.
 *
 * The game is measured as-is: the harness does not inject a skip, and an explicit SR_INPUT button
 * press can use the game's own skip path when that movie's policy allows it.
 *
 * TT: the ROTK port measured its own flow with a default window set
 * ("movie:6000-7800,attract:13200-15000"). Two Towers' flow is not known yet (its opening movie,
 * title and attract sequence have not been surveyed), so there is no default: set SR_PERFTEST_WIN
 * to the ranges of presented frames (vi fields) you want, e.g.
 *
 *   SR_PERFTEST_WIN="movie:6000-7800,title:9000-11000"
 *
 * Per window: presented fps, draws/frame, and the game thread's milliseconds per presented frame
 * (present-to-present, so a step over 16.7 ms is a frame that missed its retrace): mean, median,
 * 95th percentile, max, and the count over 16.7 ms. Results go to the log ("[perftest] ...") and
 * to JSON (PC: build/perftest.json or SR_PERFTEST_OUT; Switch: sdmc:/switch/tt/perftest.json).
 * The PC build then quits through the render thread (render_request_quit); on the Switch close
 * from HOME. Normal frame pacing stays on, as when playing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"
#include "gx_render.h"

#ifdef __SWITCH__
#define OUT_DEFAULT "sdmc:/switch/tt/perftest.json"
#define PLATFORM "switch"
#else
#define OUT_DEFAULT "build/perftest.json"
#define PLATFORM "pc"
#endif

#define MAX_WIN 8
#define WIN_NAME 32
#define WORK_MAX 65536

typedef struct {
    char name[WIN_NAME];
    unsigned long long from, to;   /* presented-frame range [from, to) */
    uint64_t t0, t1;               /* host ns at the window's first / last frame */
    unsigned long long f0, f1;     /* presented frames at the window's ends */
    unsigned long long draws;      /* draws summed over the window */
    float* work;                   /* ms per presented frame */
    unsigned n;
    int done;
} Win;

static int g_on = -1;
static Win g_win[MAX_WIN];
static int g_nwin;
static int g_parsed;
static uint64_t g_last_ns;         /* the previous present's host ns */
static int g_finished;

extern const char g_build_version[];
unsigned long long gx_frames_presented(void);

int perftest_on(void) {
    if (g_on < 0) { const char* e = getenv("SR_PERFTEST"); g_on = e && atoi(e) != 0; }
    return g_on;
}

/* si.c: the pad during a perftest run — neutral, unless SR_INPUT scripts input (then the script
 * drives the game, e.g. to reach a menu or test the game's ordinary movie-skip button path) */
void perftest_pad(GcPad* p) {
    static const GcPad neutral = {0, 0x80, 0x80, 0x80, 0x80, 0, 0};
    *p = neutral;
}

static void parse_windows(void) {
    g_parsed = 1;
    const char* s = getenv("SR_PERFTEST_WIN");
    char buf[1024];
    /* no default windows: Two Towers' flow is not surveyed yet (see the header) */
    snprintf(buf, sizeof buf, "%s", s ? s : "");
    for (char* tok = strtok(buf, ","); tok && g_nwin < MAX_WIN; tok = strtok(NULL, ",")) {
        char* colon = strchr(tok, ':');
        char* dash = colon ? strchr(colon, '-') : NULL;
        if (!colon || !dash) continue;
        Win* w = &g_win[g_nwin++];
        size_t nl = (size_t)(colon - tok);
        if (nl >= WIN_NAME) nl = WIN_NAME - 1;
        memcpy(w->name, tok, nl);
        w->name[nl] = 0;
        w->from = strtoull(colon + 1, NULL, 10);
        w->to = strtoull(dash + 1, NULL, 10);
        w->work = malloc(WORK_MAX * sizeof(float));
        rt_log("[perftest] window %s: presented frames %llu-%llu", w->name, w->from, w->to);
    }
    if (!g_nwin) rt_log("[perftest] no windows: set SR_PERFTEST_WIN=\"name:from-to,...\" (presented frames)");
}

static int cmp_float(const void* a, const void* b) {
    float x = *(const float*)a, y = *(const float*)b;
    return x < y ? -1 : x > y;
}

static void finish(void) {
    g_finished = 1;
    const char* path = getenv("SR_PERFTEST_OUT") ? getenv("SR_PERFTEST_OUT") : OUT_DEFAULT;
    FILE* f = fopen(path, "w");
    if (f) {
        fprintf(f, "{\n  \"version\": 1,\n  \"build\": \"%s\",\n  \"platform\": \"%s\",\n  \"windows\": {\n",
                g_build_version, PLATFORM);
    }
    for (int i = 0; i < g_nwin; i++) {
        Win* w = &g_win[i];
        double secs = (double)(w->t1 - w->t0) / 1e9;
        qsort(w->work, w->n, sizeof(float), cmp_float);
        double sum = 0;
        unsigned slow = 0;
        for (unsigned k = 0; k < w->n; k++) { sum += w->work[k]; slow += w->work[k] > 16.7f; }
        double fps = secs > 0 ? (double)(w->f1 - w->f0) / secs : 0;
        double draws = w->n ? (double)w->draws / w->n : 0;
        double mean = w->n ? sum / w->n : 0;
        double p50 = w->n ? w->work[w->n / 2] : 0, p95 = w->n ? w->work[w->n * 95 / 100] : 0,
               mx = w->n ? w->work[w->n - 1] : 0;
        rt_log("[perftest] %s: %.2f fps, %.1f draws/frame; frame ms: mean %.2f, median %.2f, p95 %.2f, max %.2f; "
               "%u of %u frames over 16.7 ms", w->name, fps, draws, mean, p50, p95, mx, slow, w->n);
        if (f)
            fprintf(f, "    \"%s\": {\"fps\": %.3f, \"draws_per_frame\": %.2f, \"frame_ms_mean\": %.3f, "
                       "\"frame_ms_p50\": %.3f, \"frame_ms_p95\": %.3f, \"frame_ms_max\": %.3f, "
                       "\"frames_over_16ms\": %u, \"frames\": %u}%s\n",
                    w->name, fps, draws, mean, p50, p95, mx, slow, w->n, i + 1 < g_nwin ? "," : "");
    }
    if (f) {
        fprintf(f, "  }\n}\n");
        fclose(f);
        rt_log("[perftest] results written to %s", path);
    } else {
        rt_log("[perftest] cannot write %s", path);
    }
#ifdef __SWITCH__
    rt_log("[perftest] done (close from HOME)");
#else
    render_request_quit();  /* the render thread exits cleanly (no exit() under a presented frame) */
#endif
}

/* gx_render.c, once per presented frame, on the game thread, with that frame's draw count */
void perftest_present(unsigned long long ndraws) {
    if (!perftest_on() || g_finished) return;
    if (!g_parsed) parse_windows();
    uint64_t now = platform_now_ns();
    unsigned long long f = gx_frames_presented();
    for (int i = 0; i < g_nwin; i++) {
        Win* w = &g_win[i];
        if (w->done || f < w->from || f >= w->to) continue;
        if (!w->t0) { w->t0 = now; w->f0 = f; }
        if (g_last_ns && w->n < WORK_MAX)
            w->work[w->n++] = (float)((double)(now - g_last_ns) / 1e6);
        w->draws += ndraws;
        w->t1 = now;
        w->f1 = f + 1;
        if (f + 1 >= w->to) {
            w->done = 1;
            rt_log("[perftest] %s measured (%u frames)", w->name, w->n);
        }
    }
    g_last_ns = now;
    int all = g_nwin > 0;
    for (int i = 0; i < g_nwin; i++) all &= g_win[i].done;
    if (all) finish();
}
