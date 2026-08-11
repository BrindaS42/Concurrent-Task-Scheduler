#ifndef QUEUE_H
#define QUEUE_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include "task.h"

/*
 * BoundedQueue represents a thread-safe circular ring buffer.
 * Synchronization is handled via a POSIX mutex and two condition variables:
 *  - not_empty: signaled when a task is enqueued (producers -> workers)
 *  - not_full:  signaled when a task is dequeued (workers -> producers)
 */
typedef struct {
    Task *buffer;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t count;
    bool shutdown;

    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} BoundedQueue;

/*
 * Initialize queue with given capacity.
 * Returns true on success, false on allocation/pthread initialization failure.
 */
bool queue_init(BoundedQueue *q, size_t capacity);

/*
 * Destroy queue resources (mutex, condition variables, buffer).
 */
void queue_destroy(BoundedQueue *q);

/*
 * Thread-safe enqueue operation.
 * Blocks if queue is full until space is available or shutdown is requested.
 * Returns true if task enqueued, false if queue is shutting down.
 */
bool queue_enqueue(BoundedQueue *q, Task task);

/*
 * Thread-safe dequeue operation.
 * Blocks if queue is empty until a task is available or shutdown is active.
 * Returns true if a task was copied to *out_task, false if queue is empty and shutting down.
 */
bool queue_dequeue(BoundedQueue *q, Task *out_task);

/*
 * Signal queue shutdown.
 * Sets shutdown flag to true and broadcasts to all waiting producers and workers.
 */
void queue_shutdown(BoundedQueue *q);

#endif /* QUEUE_H */
