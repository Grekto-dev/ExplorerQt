/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test shim (LD_PRELOAD): the system refuses inotify, as when the per-user limits are exhausted.
 *   default                      : inotify_init/inotify_init1 fail with EMFILE (/proc/sys/fs/inotify/max_user_instances reached)
 *   NOINOTIFY_WATCHES=1 (env)    : the instance is created but inotify_add_watch fails with ENOSPC (max_user_watches reached) */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>

static int watches_mode(void) { return getenv("NOINOTIFY_WATCHES") != NULL; }

int inotify_init(void) {
    static int (*real)(void);
    if(!watches_mode()) { errno = EMFILE; return -1; }
    if(!real) real = (int (*)(void))dlsym(RTLD_NEXT, "inotify_init");
    return real();
}
int inotify_init1(int flags) {
    static int (*real)(int);
    if(!watches_mode()) { errno = EMFILE; return -1; }
    if(!real) real = (int (*)(int))dlsym(RTLD_NEXT, "inotify_init1");
    return real(flags);
}
int inotify_add_watch(int fd, const char* path, uint32_t mask) {
    static int (*real)(int, const char*, uint32_t);
    if(watches_mode()) { errno = ENOSPC; return -1; }
    if(!real) real = (int (*)(int, const char*, uint32_t))dlsym(RTLD_NEXT, "inotify_add_watch");
    return real(fd, path, mask);
}
