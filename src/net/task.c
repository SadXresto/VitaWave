#include "net/task.h"

#include "core/log.h"
#include "core/thread.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TASK_WORKERS 3

struct VwTask {
    void        *ctx;
    TaskRunFn    run;
    TaskDeliverFn deliver;
    char         name[24];
    bool         done;
    bool         delivered;
    VwTask      *next;
};

static pthread_mutex_t s_lock;
static pthread_cond_t  s_cv;
static Thread          s_workers[TASK_WORKERS];
static VwTask         *s_head;
static VwTask         *s_tail;
static bool            s_started;
static bool            s_running;

static void task_queue_push(VwTask *t) {
    t->next = NULL;
    if (s_tail)
        s_tail->next = t;
    else
        s_head = t;
    s_tail = t;
    pthread_cond_signal(&s_cv);
}

static VwTask *task_queue_pop(void) {
    VwTask *t = s_head;
    if (t) {
        s_head = t->next;
        if (!s_head) s_tail = NULL;
    }
    return t;
}

static void *task_worker(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&s_lock);
        while (s_running && !s_head) pthread_cond_wait(&s_cv, &s_lock);
        if (!s_running) {
            pthread_mutex_unlock(&s_lock);
            break;
        }
        VwTask *t = task_queue_pop();
        pthread_mutex_unlock(&s_lock);
        if (!t) continue;
        if (t->run) t->run(t->ctx);
        pthread_mutex_lock(&s_lock);
        t->done = true;
        pthread_mutex_unlock(&s_lock);
    }
    return NULL;
}

void task_init(void) {
    if (s_started) return;
    pthread_mutex_init(&s_lock, NULL);
    pthread_cond_init(&s_cv, NULL);
    s_running = true;
    for (int i = 0; i < TASK_WORKERS; ++i) {
        char name[16];
        snprintf(name, sizeof name, "vw-task%d", i);
        if (!thread_start(&s_workers[i], task_worker, NULL, name)) {
            LOGE("task: worker %d failed to start", i);
            s_workers[i].running = false;
        }
    }
    s_started = true;
}

void task_shutdown(void) {
    if (!s_started) return;
    pthread_mutex_lock(&s_lock);
    s_running = false;
    pthread_cond_broadcast(&s_cv);
    pthread_mutex_unlock(&s_lock);
    for (int i = 0; i < TASK_WORKERS; ++i)
        if (s_workers[i].running) thread_join(&s_workers[i]);
    pthread_mutex_lock(&s_lock);
    while (s_head) {
        VwTask *t = task_queue_pop();
        free(t);
    }
    pthread_mutex_unlock(&s_lock);
    pthread_mutex_destroy(&s_lock);
    pthread_cond_destroy(&s_cv);
    s_started = false;
}

VwTask *task_submit(void *ctx, TaskRunFn run, TaskDeliverFn deliver, const char *name) {
    if (!s_started || !run) return NULL;
    VwTask *t = (VwTask *)calloc(1, sizeof(VwTask));
    if (!t) return NULL;
    t->ctx = ctx;
    t->run = run;
    t->deliver = deliver;
    if (name) {
        strncpy(t->name, name, sizeof t->name - 1);
        t->name[sizeof t->name - 1] = '\0';
    }
    pthread_mutex_lock(&s_lock);
    task_queue_push(t);
    pthread_mutex_unlock(&s_lock);
    return t;
}

bool task_done(VwTask *t) {
    if (!t) return true;
    pthread_mutex_lock(&s_lock);
    bool done = t->done;
    pthread_mutex_unlock(&s_lock);
    return done;
}

bool task_poll(VwTask *t) {
    if (!t) return false;
    pthread_mutex_lock(&s_lock);
    bool ready = t->done && !t->delivered;
    if (ready) t->delivered = true;
    pthread_mutex_unlock(&s_lock);
    if (ready && t->deliver) t->deliver(t->ctx);
    return ready;
}

void task_release(VwTask *t) { free(t); }

bool task_poll_and_release(VwTask **slot) {
    if (!slot || !*slot) return false;
    VwTask *t = *slot;
    if (task_poll(t)) {
        task_release(t);
        *slot = NULL;
        return true;
    }
    return false;
}
