// VitaWave - thin pthread helpers (VitaSDK ships pthreads on newlib)
#ifndef VW_THREAD_H
#define VW_THREAD_H

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>

typedef void *(*ThreadFn)(void *arg);

typedef struct {
    pthread_t handle;
    bool      running;
} Thread;

bool thread_start(Thread *t, ThreadFn fn, void *arg, const char *name);
void thread_join(Thread *t);
void thread_sleep_ms(int ms);
void thread_set_name(const char *name);

// Mutex + condvar wrapper used by the engine modules.
typedef struct {
    pthread_mutex_t m;
} Mutex;

void mutex_init(Mutex *m);
void mutex_lock(Mutex *m);
void mutex_unlock(Mutex *m);

typedef struct {
    pthread_mutex_t m;
    pthread_cond_t  cv;
} Cond;

void cond_init(Cond *c);
void cond_wait_ms(Cond *c, Mutex *m, int ms);
void cond_signal(Cond *c);
void cond_broadcast(Cond *c);

#endif
