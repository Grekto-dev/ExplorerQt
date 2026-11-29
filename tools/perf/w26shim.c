/* SPDX-License-Identifier: GPL-2.0-or-later
 * LD_PRELOAD shim for the w26 perf baseline (no perf_event_open here: perf_event_paranoid=4).
 *  - W26_PROF=<file>   SIGPROF/ITIMER_PROF sampler (W26_HZ, default 250): raw backtraces + /proc/self/maps, written to <file>.<n> on SIGUSR1 (then reset) and at exit
 *  - SIGUSR2           malloc_trim(0) and malloc_info + mallinfo2 dumped to $W26_MALLOC (appended)
 *  - W26_TIMERFD=<f>   counts timerfd_settime / poll wakeups? (kept simple: logs timerfd_settime calls with interval)
 * Build: gcc -O1 -g -fPIC -shared -o w26shim.so w26shim.c -ldl -lpthread
 */
#define _GNU_SOURCE
#include <errno.h>
#include <execinfo.h>
#include <malloc.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <dlfcn.h>
#include <sys/syscall.h>
#include <fcntl.h>

#define MAXS 400000
#define DEPTH 40
static void *(*samples)[DEPTH];
static int ndepth[MAXS];
static unsigned tids[MAXS];
static volatile int ns;
static const char *proffile;
static const char *mallocfile;
static const char *tfdfile;

static void on_prof(int sig, siginfo_t *si, void *uc) {
    (void)sig; (void)si; (void)uc;
    int i = __sync_fetch_and_add(&ns, 1);
    if (i >= MAXS) { ns = MAXS; return; }
    ndepth[i] = backtrace(samples[i], DEPTH);
    tids[i] = (unsigned)syscall(SYS_gettid);
}
static int dumpno;
static void dump_prof(void) {
    if (!proffile) return;
    int n = ns > MAXS ? MAXS : ns;
    char name[1024]; snprintf(name, sizeof name, "%s.%d", proffile, dumpno++);
    FILE *f = fopen(name, "w");
    if (!f) return;
    FILE *m = fopen("/proc/self/maps", "r");
    char line[1024];
    while (m && fgets(line, sizeof line, m)) fprintf(f, "M %s", line);
    if (m) fclose(m);
    for (int i = 0; i < n; i++) {
        fprintf(f, "S %u", tids[i]);
        for (int d = 0; d < ndepth[i]; d++) fprintf(f, " %lx", (unsigned long)samples[i][d]);
        fputc('\n', f);
    }
    fclose(f);
}
static void on_usr1(int s) { (void)s; dump_prof(); ns = 0; } /* each SIGUSR1 = one file <W26_PROF>.<n>, then the counter restarts */
static void on_usr2(int s) {
    (void)s;
    if (!mallocfile) return;
    FILE *f = fopen(mallocfile, "a");
    if (!f) return;
    struct mallinfo2 b = mallinfo2();
    fprintf(f, "<before arena=%zu inuse=%zu free=%zu mmap=%zu keepcost=%zu />\n", b.arena, b.uordblks, b.fordblks, b.hblkhd, b.keepcost);
    int r = malloc_trim(0);
    struct mallinfo2 a = mallinfo2();
    fprintf(f, "<after trim=%d arena=%zu inuse=%zu free=%zu mmap=%zu keepcost=%zu />\n", r, a.arena, a.uordblks, a.fordblks, a.hblkhd, a.keepcost);
    malloc_info(0, f);
    fclose(f);
}
int timerfd_settime(int fd, int flags, const struct itimerspec *nv, struct itimerspec *old) {
    static int (*real)(int, int, const struct itimerspec *, struct itimerspec *);
    if (!real) real = dlsym(RTLD_NEXT, "timerfd_settime");
    if (tfdfile) {
        int o = open(tfdfile, O_WRONLY | O_APPEND | O_CREAT, 0600);
        if (o >= 0) {
            char b[200]; struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
            int n = snprintf(b, sizeof b, "%ld.%06ld tid=%ld fd=%d value=%ld.%09ld interval=%ld.%09ld\n", (long)t.tv_sec, t.tv_nsec / 1000, (long)syscall(SYS_gettid), fd,
                             (long)nv->it_value.tv_sec, nv->it_value.tv_nsec, (long)nv->it_interval.tv_sec, nv->it_interval.tv_nsec);
            if (write(o, b, n) < 0) {}
            close(o);
        }
    }
    return real(fd, flags, nv, old);
}

/* W26_QSS=<file>: log every QWidget::setStyleSheet(const QString&) call: time, widget, length (UTF-16 units), FNV hash of the text (identical re-application shows as a repeated hash on the same widget) */
struct W26QStr { void *d; unsigned short *ptr; long size; };
void _ZN7QWidget13setStyleSheetERK7QString(void *self, const struct W26QStr *s) {
    static void (*real)(void *, const struct W26QStr *);
    if (!real) real = dlsym(RTLD_NEXT, "_ZN7QWidget13setStyleSheetERK7QString");
    const char *f = getenv("W26_QSS");
    if (f && s) {
        unsigned long h = 1469598103934665603UL;
        for (long i = 0; i < s->size && s->ptr; i++) { h ^= s->ptr[i]; h *= 1099511628211UL; }
        FILE *o = fopen(f, "a");
        if (o) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); fprintf(o, "%ld.%06ld %p %ld %016lx\n", (long)t.tv_sec, t.tv_nsec / 1000, self, s->size, h); fclose(o); }
    }
    real(self, s);
}
__attribute__((constructor)) static void init(void) {
    mallocfile = getenv("W26_MALLOC");
    tfdfile = getenv("W26_TIMERFD");
    signal(SIGUSR2, on_usr2);
    proffile = getenv("W26_PROF");
    if (!proffile) return;
    /* the shim is also preloaded into `nice`/`strace` wrappers: an armed ITIMER_PROF survives exec and would kill the app with SIGPROF; only the app arms it */
    if (strncmp(program_invocation_short_name, "win11-explorer", 14) != 0) { proffile = NULL; return; }
    void *tmp[4]; backtrace(tmp, 4); /* load libgcc outside the handler */
    samples = calloc(MAXS, sizeof *samples);
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_prof; sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &sa, NULL);
    signal(SIGUSR1, on_usr1);
    int hz = getenv("W26_HZ") ? atoi(getenv("W26_HZ")) : 250;
    struct itimerval it = {{0, 1000000 / hz}, {0, 1000000 / hz}};
    setitimer(ITIMER_PROF, &it, NULL);
}
__attribute__((destructor)) static void fini(void) { dump_prof(); }
