// VitaWave - tiny background task pool. `run` executes on a worker thread,
// `deliver` executes on the UI thread when the caller polls, so results can
// touch GPU resources safely.
#ifndef VW_TASK_H
#define VW_TASK_H

#include <stdbool.h>

typedef struct VwTask VwTask;

typedef void (*TaskRunFn)(void *ctx);
typedef void (*TaskDeliverFn)(void *ctx);

void task_init(void);
void task_shutdown(void);

VwTask *task_submit(void *ctx, TaskRunFn run, TaskDeliverFn deliver, const char *name);

// Returns true once, on the first frame after `deliver` has run.
bool task_poll(VwTask *t);
bool task_done(VwTask *t);

// Frees the task. Only call after task_poll() returned true, or when the task
// was created but never started (submit failed returns NULL anyway).
void task_release(VwTask *t);

// Convenience: if t is non NULL, polls, releases and clears the pointer.
bool task_poll_and_release(VwTask **slot);

#endif
