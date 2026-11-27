/* Entry point: tt [path to the disc image] (default: platform_disc_path) */
#ifdef SR_IOS
#include <SDL.h>
#endif
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>
#include <time.h>

#include "gx.h"
#include "gx_render.h"
#include "recomp_table.h"
#include "runtime.h"
#include "settings.h"

static Cpu g_main_cpu;

static int env_switch(const char* name) {
    const char* value = getenv(name);
    return value && value[0] && strcmp(value, "0") != 0;
}

extern int g_ppc_trace;
void cpu_dump_trace(void);
void mmio_dump(void);
void sched_dump(void);

/* SR_WATCHDOG=N: record function entries and, after N seconds, dump where the game is and exit
 * (SR_WATCHDOG_NOTRACE=1: without the function-entry record) */
static int watchdog(void* arg) {
    struct timespec ts = {(time_t)(intptr_t)arg, 0};
    thrd_sleep(&ts, NULL);
    rt_log("[watchdog] %d s elapsed", (int)(intptr_t)arg);
    cpu_dump_trace();
    mmio_dump();
    sched_dump();
    fflush(stderr);
    _Exit(3);
}

/* SR_BEAT=1 (bring-up): once a second, how fast guest functions run, where the guest's CPU is, how
 * far the devices have got, and how the guest threads are handing the CPU around. The function
 * counter is a global the generated PPC_ENTER increments (cpu.c). */
#define BEAT_TOP 6
static int beat_thread(void* arg) {
    (void)arg;
    extern unsigned long long g_ppc_calls;
    extern volatile uint32_t g_ppc_cur_fn;
    uint32_t sched_running_ctx(void);
    unsigned long long c0 = 0, irq0[32] = {0};
    unsigned beat = 0;
    for (;;) {
        struct timespec ts = {1, 0};
        thrd_sleep(&ts, NULL);
        unsigned long long c = g_ppc_calls;

        /* where the CPU is: 2000 samples 400 us apart (a spin loop shows up as one function) */
        static struct { uint32_t ctx, fn; unsigned n; } hist[128];
        unsigned hn = 0;
        memset(hist, 0, sizeof hist);
        for (int k = 0; k < 2000; k++) {
            uint32_t f = g_ppc_cur_fn, run = sched_running_ctx();
            unsigned j;
            for (j = 0; j < hn; j++) if (hist[j].ctx == run && hist[j].fn == f) { hist[j].n++; break; }
            if (j == hn && hn < 128) { hist[hn].ctx = run; hist[hn].fn = f; hist[hn].n = 1; hn++; }
            struct timespec sample = {0, 400000};
            nanosleep(&sample, NULL);
        }
        char cpu[220] = "";
        int off = 0;
        uint32_t top_fn[BEAT_TOP] = {0}, top_ctx[BEAT_TOP] = {0};
        unsigned top_n[BEAT_TOP] = {0};
        for (unsigned j = 0; j < hn; j++) {
            int k = 0;
            while (k < BEAT_TOP && (top_n[k] >= hist[j].n)) k++;
            if (k == BEAT_TOP) continue;
            for (int m = BEAT_TOP - 1; m > k; m--) top_fn[m] = top_fn[m - 1], top_n[m] = top_n[m - 1];
            top_fn[k] = hist[j].fn, top_n[k] = hist[j].n, top_ctx[k] = hist[j].ctx;
        }
        for (int k = 0; k < BEAT_TOP && top_n[k]; k++)
            off += snprintf(cpu + off, sizeof cpu - off, " %08X:%08X(%u%%)", top_ctx[k], top_fn[k], top_n[k] / 20);

        /* interrupts raised and delivered over this second */
        unsigned long long os_irq_raised(int), os_irq_delivered(int);
        char irqs[220] = "";
        off = 0;
        for (int id = 0; id < 32; id++) {
            unsigned long long r = os_irq_raised(id), d = os_irq_delivered(id);
            unsigned long long dr = r - irq0[id];
            irq0[id] = r;
            if (dr || d) off += snprintf(irqs + off, sizeof irqs - off, " %d:%llu/%llu", id, dr, d);
        }

        /* guest context switches, by (from context, to context) pair */
        unsigned long long ho_total, ho_n[24];
        uint32_t ho_from[24], ho_to[24];
        int ho_k;
        void handoff_pairs(unsigned long long*, uint32_t*, uint32_t*, unsigned long long*, int*);
        handoff_pairs(&ho_total, ho_from, ho_to, ho_n, &ho_k);
        char ho[256] = "";
        off = 0;
        for (int i = 0; i < ho_k && off < (int)sizeof ho - 24; i++)
            off += snprintf(ho + off, sizeof ho - off, " %08X>%08X(%llu)", ho_from[i], ho_to[i], ho_n[i]);

        /* the display library's handshake state and its retrace callbacks.
         * ROTK printed the LLDisp_Gc.c struct at 0x8019D830 and three callback words; Two Towers
         * has not been surveyed for its own display library yet, so those fields are left out
         * until its addresses are read out of the binary (docs/PORTING_REFERENCE.md §7). */
        size_t gx_gp_backlog(void);
        unsigned long long gx_frames_presented(void);

        rt_log("[beat] %lluM calls (+%llu/s), CPU%s", c / 1000000ull, c - c0, cpu);
        {   /* the SR_BEAT_WIN range, if one was asked for */
            extern unsigned long long g_ppc_win_calls;
            static unsigned long long w0;
            unsigned long long w = g_ppc_win_calls;
            extern uint32_t g_ppc_win_hi;
            if (g_ppc_win_hi) rt_log("[beat] module entries +%llu/s", w - w0);
            w0 = w;
        }
        rt_log("[beat] irq%s, switches +%llu%s", irqs, ho_total, ho);
        rt_log("[beat] display: GP backlog %llu; VI fields %u, %llu frames, disc %llu MB",
               (unsigned long long)gx_gp_backlog(), vi_field_count(), gx_frames_presented(),
               (unsigned long long)(di_bytes_read() >> 20));
        if (++beat % 3 == 0) sched_dump();  /* thread states, every ~3 s */
        c0 = c;
    }
    return 0;
}

/* SR_WATCH=ADDR,VALUE (hex): a spare thread spins on a guest word and, the moment it holds VALUE
 * (SR_WATCH=ADDR,~VALUE: the moment it stops holding VALUE), dumps the function trace (with
 * SR_WATCHDOG on) and the threads: finds who overwrites memory */
static uint32_t g_watch_addr, g_watch_val, g_watch_more[3];
static int g_watch_leave;
static int watch_thread(void* arg) {
    (void)arg;
    rt_thread_pin(3);
    uint32_t last = mem_r32(g_watch_addr);
    rt_log("[watch] %08X = %08X, waiting for %08X", g_watch_addr, last, g_watch_val);
    for (;;) {
        uint32_t v = mem_r32(g_watch_addr);
        if (g_watch_leave == 2) {  /* SR_WATCH=ADDR,*[,ADDR2,ADDR3,ADDR4]: log every change */
            static uint32_t prev[3];
            if (v != last) {
                extern volatile uint32_t g_ppc_cur_fn;
                rt_log("[watch] %08X: %08X -> %08X (field %u, after fn %08X lr %08X)", g_watch_addr, last, v,
                       vi_field_count(), g_ppc_cur_fn, g_ppc_cur_lr);
                platform_sample_threads();
            }
            last = v;
            for (int k = 0; k < 3; k++) {
                if (!g_watch_more[k]) continue;
                uint32_t u = mem_r32(g_watch_more[k]);
                if (u != prev[k]) rt_log("[watch] %08X: %08X -> %08X (field %u)", g_watch_more[k], prev[k], u, vi_field_count());
                prev[k] = u;
            }
            continue;
        }
        if (v != last && (g_watch_leave ? last == g_watch_val : v == g_watch_val)) {
            platform_sample_threads();
            rt_log("[watch] %08X changed %08X -> %08X", g_watch_addr, last, v);
            for (uint32_t a = (g_watch_addr & ~31u) - 0x40; a < (g_watch_addr & ~31u) + 0x60; a += 32)
                rt_log("[watch]   %08X: %08X %08X %08X %08X %08X %08X %08X %08X", a, mem_r32(a), mem_r32(a + 4), mem_r32(a + 8),
                       mem_r32(a + 12), mem_r32(a + 16), mem_r32(a + 20), mem_r32(a + 24), mem_r32(a + 28));
            cpu_dump_trace();
            sched_dump();
            fflush(stderr);
            return 0;
        }
        last = v;
    }
}

static int game_thread(void* arg) {
    (void)arg;
    rt_thread_pin(0);
    profile_register_thread();
    sched_enter_boot_thread();
    ppc_enter_guest_thread();  /* the Switch's generated code reads the memory base from x28 */
    g_running_cpu = &g_main_cpu;
    g_main_cpu.pc = g_recomp_entry_point;
    ppc_dispatch(&g_main_cpu);
    rt_fatal("the game's entry point returned");
}

extern const char g_build_version[]; /* build/<target>/gen/version.c, written by configure.py */

#if defined(__ANDROID__) || defined(SR_IOS)
#include <SDL_main.h>  /* SDLActivity (Android) / SDL's UIKit app delegate (iOS) start the program at SDL_main */
int platform_android_args(int argc, char** argv);
#endif

#ifdef SR_IOS
/* a message before the game's own window exists: UIKit shows an alert only over a visible window, so open
 * a plain one on the scene first (without it the alert waited unseen on a black screen) */
static void ios_message(const char* title, const char* text) {
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window* w = SDL_CreateWindow("The Two Towers", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_ALLOW_HIGHDPI);
    void ios_attach_window(SDL_Window* win);  /* ios_scene.m: onto the app's window scene, or it stays unseen */
    if (w) ios_attach_window(w);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title, text, w);
    if (w) SDL_DestroyWindow(w);
}
#endif

int main(int argc, char** argv) {
#if defined(__ANDROID__) || defined(SR_IOS)
    argc = platform_android_args(argc, argv);  /* launch arguments KEY=VALUE -> environment */
#endif
    platform_init();
    rt_log("[build] %s", g_build_version);
    {   /* Switch: pick the account, hand the shared save and settings to it, before either is
         * opened (the memory card is the player's progress) */
        platform_prepare_account_files();
    }
    {   /* SR_ACCOUNT_TEST=<dir> (test): exercise the per-account handover without a console */
        const char* t = getenv("SR_ACCOUNT_TEST");
        if (t && t[0]) {
            const char* uid = getenv("SR_UID");
            account_files_prepare(t, uid && uid[0] ? uid : "00112233445566778899aabbccddeeff", "test");
        }
    }
    {   /* SR_CLOCKBENCH=1: what one clock read costs here (the per-call HLE profiler pays two) */
        const char* cb = getenv("SR_CLOCKBENCH");
        if (cb && cb[0] && strcmp(cb, "0") != 0) {
            enum { N = 200000 };
            volatile uint64_t sink = 0;
            uint64_t t0 = platform_now_ns();
            for (int i = 0; i < N; i++) sink += platform_now_ns();
            uint64_t t1 = platform_now_ns();
            uint64_t r0 = rt_ticks();
            for (int i = 0; i < N; i++) sink += rt_ticks();
            uint64_t r1 = rt_ticks();
            rt_log("[clock] platform_now_ns %.1f ns/call, rt_ticks %.1f ns/call (%d calls each, sink %llu)",
                   (double)(t1 - t0) / N, (double)(r1 - r0) * 2000.0 / 81.0 / N, (int)N,
                   (unsigned long long)sink);
        }
    }
    const char* disc = argc > 1 ? argv[1] : platform_disc_path();
    mem_init();
    settings_load();
#if !defined(__ANDROID__) && !defined(SR_IOS)
    const char* dffplay = getenv("SR_DFFPLAY");
    if (dffplay) {
        /* A captured FIFO frame is a renderer-only test: no disc, boot code, or opening movie. */
        int gx_dff_play(const char* path);
        setenv("SR_GX_SYNC", "1", 0);
        cpu_init(&g_main_cpu);
        sched_init();
        gx_init();
        render_start();
        /* SR_DFFPLAY_COUNT=N (benchmark): play the same frame N times, timed per frame */
        const char* count = getenv("SR_DFFPLAY_COUNT");
        int repeats = count ? atoi(count) : 1;
        if (repeats < 1) repeats = 1;
        for (int i = 0; i < repeats; i++) {
            uint64_t t0 = rt_ticks();
            if (!gx_dff_play(dffplay)) exit(1);
            rt_log("[dffplay] frame %d wall %.2f ms", i + 1, (rt_ticks() - t0) * 1000.0 / 40500000.0);
        }
        for (;;) {
            struct timespec ts = {3600, 0};
            thrd_sleep(&ts, NULL);
        }
    }
#endif
#if !defined(__SWITCH__) && !defined(__ANDROID__) && !defined(SR_IOS)
    if (getenv("SR_BUGREPORT")) {  /* test: the menu's "Save a bug report" at start-up */
        int platform_bug_report(char* name, size_t n);
        char name[64];
        platform_bug_report(name, sizeof name);
    }
#endif
    { void netplay_init(void); netplay_init(); }
    { void update_check_start(void); update_check_start(); }  /* newer release on GitHub? (banner) */  /* SR_RECORD / SR_REPLAY / SR_NET (they turn SR_DETCLOCK on) */
#ifdef SR_IOS
    if (argc <= 1) {  /* no image yet (a Sideloadly install starts empty): say where it goes, not just close */
        FILE* f = fopen(disc, "rb");
        if (!f) {
            rt_log("[ios] no disc image in Documents or Documents/baserom");
            fflush(stderr);
            ios_message( "The Two Towers needs your disc image",
                "Copy your own The Lord of the Rings: The Two Towers (USA) disc image (.iso) into this app's folder, then open the game again.\n\n"
                "From a Mac: connect the device, open it in Finder, Files tab, and drag the .iso onto the game.\n"
                "From a PC: the same in iTunes or the Apple Devices app (File Sharing).\n"
                "On the device: Files app > On My iPhone (iPad) > The Two Towers.");
            exit(0);
        }
        /* opened while Finder was still copying it: the game hung at its first big read (2026-11-08) */
        long long size = fseeko(f, 0, SEEK_END) == 0 ? (long long)ftello(f) : -1;
        fclose(f);
        /* still being written (Finder may make the file full size first): size or time changes within 1.5 s */
        struct stat s1, s2;
        /* only when it changed in the last 2 minutes: a finished copy keeps the image's own (older) date */
        if (stat(disc, &s1) == 0 && time(NULL) - s1.st_mtimespec.tv_sec < 120) {
            struct timespec ts = {1, 500000000};
            thrd_sleep(&ts, NULL);
            if (stat(disc, &s2) == 0 && (s2.st_size != s1.st_size || s2.st_mtimespec.tv_sec != s1.st_mtimespec.tv_sec ||
                                         s2.st_mtimespec.tv_nsec != s1.st_mtimespec.tv_nsec)) {
                rt_log("[ios] the disc image is still being written (%lld -> %lld bytes)", (long long)s1.st_size,
                       (long long)s2.st_size);
                fflush(stderr);
                ios_message("The disc image is still copying",
                    "Your disc image is still being copied to this device.\n\n"
                    "Wait until Finder has finished (its progress circle is gone), then open the game again.");
                exit(0);
            }
        }
        if (size >= 0 && size < 1459978240LL) {
            rt_log("[ios] the disc image is only %lld bytes (a full one: 1459978240)", size);
            fflush(stderr);
            ios_message("The disc image is incomplete",
                "Your disc image is smaller than a full The Two Towers (USA) disc.\n\n"
                "If it is still being copied, wait until Finder has finished, then open the game again. Otherwise "
                "copy a clean, full .iso again (not RVZ, CISO or a trimmed image).");
            exit(0);
        }
    }
#endif
    if (!disc_open(disc)) rt_fatal("cannot open the disc image %s", disc);
    load_game();
    cpu_init(&g_main_cpu);
    /* TT: the ROTK port ran a Sofdec HLE self-test here (SR_HLETEST=1 / SR_HLEBENCH=1, comparing
     * the native kernels against the game's own recompiled code, bit for bit). Two Towers has no
     * Sofdec; when its Bink path is ported, give it the same self-test hook. */
    /* Start the optional counters only after the pre-game self-test/benchmark: those calls are
     * synthetic and would otherwise contaminate the first 120-frame report. platform_init() has
     * already read the Switch's env.txt, so the switches are final by now. */
    rt_log_prof_init();
    sched_init();
    gx_init();
    render_start();
    dsp_init();
    if (env_switch("SR_ARAMTEST")) exit(dsp_aram_selftest());
    di_init();
    {
        const char* card = getenv("SR_CARD");
        int perftest_on(void); int netplay_online_save(void);
        /* SR_PERFTEST, and online play (the generated save, docs/ONLINE.md): a fresh card in memory;
         * the player's save is left alone */
        if (perftest_on() || netplay_online_save()) exi_init(NULL);
        else exi_init(card ? card : platform_save_path());
    }
    { void netplay_connect(void); netplay_connect(); }  /* online: meet the other machine first */
    vi_init();
    const char* wd = getenv("SR_WATCHDOG");
    if (wd && atoi(wd) > 0) {
        g_ppc_trace = !getenv("SR_WATCHDOG_NOTRACE");  /* the trace slows the game: may hide races */
        rt_thread_start(watchdog, (void*)(intptr_t)atoi(wd));
    }
    const char* w = getenv("SR_WATCH");
    if (w && sscanf(w, "%x,", &g_watch_addr) == 1 && strchr(w, ',')) {
        const char* v = strchr(w, ',') + 1;
        g_watch_leave = *v == '~' ? 1 : *v == '*' ? 2 : 0;
        g_watch_val = (uint32_t)strtoul(v + (g_watch_leave != 0), NULL, 16);
        const char* m = strchr(v, ',');
        for (int k = 0; k < 3 && m; k++, m = strchr(m + 1, ',')) g_watch_more[k] = (uint32_t)strtoul(m + 1, NULL, 16);
        rt_thread_start(watch_thread, NULL);
    }
    if (getenv("SR_BEAT")) {
        /* bring-up heartbeat (SR_BEAT=1): once a second, how fast guest functions are running, where
         * the guest is (fn), and the device-side progress (VI fields, disc bytes, AX lists). */
        extern volatile int g_ppc_count_on;
        g_ppc_count_on = 1;
        {
            const char* win = getenv("SR_BEAT_WIN");
            unsigned lo = 0, hi = 0;
            if (win && sscanf(win, "%x-%x", &lo, &hi) == 2 && hi > lo) {
                extern uint32_t g_ppc_win_lo, g_ppc_win_hi;
                g_ppc_win_lo = lo, g_ppc_win_hi = hi;
                rt_log("[beat] counting entries in %08X-%08X", lo, hi);
            }
        }
        rt_thread_start(beat_thread, NULL);
    }
    rt_log("[boot] %u recompiled functions, %u native replacements; starting at %08X",
           g_recomp_func_count, g_recomp_hle_count, g_recomp_entry_point);
    /* the game's boot code runs on a thread of our own (a large stack: guest calls are host calls);
     * this thread only waits */
    profile_start();
    rt_thread_start(game_thread, NULL);
#ifdef SR_IOS
    { void render_main_loop(void); render_main_loop(); }  /* never returns (render_vk.c) */
#endif
    for (;;) {
        struct timespec ts = {3600, 0};
        thrd_sleep(&ts, NULL);
    }
}
