#include "core/thread.h"

#include "core/log.h"

#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(VITA)
#include <psp2/kernel/threadmgr.h>
#endif

typedef struct {
    ThreadFn fn;
    void    *arg;
    char     name[32];
} ThreadStart;

static void *thread_trampoline(void *p) {
    ThreadStart ts = *(ThreadStart *)p;
    free(p);
    thread_set_name(ts.name);
    return ts.fn(ts.arg);
}

bool thread_start(Thread *t, ThreadFn fn, void *arg, const char *name) {
    memset(t, 0, sizeof *t);
    ThreadStart *ts = (ThreadStart *)malloc(sizeof(ThreadStart));
    if (!ts) return false;
    ts->fn = fn;
    ts->arg = arg;
    snprintf(ts->name, sizeof ts->name, "%s", name ? name : "vw-thread");
    int rc = pthread_create(&t->handle, NULL, thread_trampoline, ts);
    if (rc != 0) {
        LOGE("pthread_create(%s) failed: %d", ts->name, rc);
        free(ts);
        return false;
    }
    t->running = true;
    return true;
}

void thread_join(Thread *t) {
    if (t->running) {
        pthread_join(t->handle, NULL);
        t->running = false;
    }
}

void thread_sleep_ms(int ms) {
    if (ms <= 0) {
        sched_yield();
        return;
    }
#if defined(VITA)
    sceKernelDelayThread((SceUInt32)ms * 1000);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

void thread_set_name(const char *name) {
    (void)name;
    // VitaSDK's newlib has no portable thread-name call; the name is only used
    // in the host build's debugger, so this stays a no-op on hardware.
}

void mutex_init(Mutex *m) { pthread_mutex_init(&m->m, NULL); }
void mutex_lock(Mutex *m) { pthread_mutex_lock(&m->m); }
void mutex_unlock(Mutex *m) { pthread_mutex_unlock(&m->m); }

void cond_init(Cond *c) {
    pthread_cond_init(&c->cv, NULL);
}

void cond_wait_ms(Cond *c, Mutex *m, int ms) {
    if (ms <= 0) {
        pthread_cond_wait(&c->cv, &m->m);
        return;
    }
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&c->cv, &m->m, &ts);
}

void cond_signal(Cond *c) { pthread_cond_signal(&c->cv); }
void cond_broadcast(Cond *c) { pthread_cond_broadcast(&c->cv); }
