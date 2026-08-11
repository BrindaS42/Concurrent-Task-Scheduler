#include "queue.h"
#include <stdlib.h>

bool queue_init(BoundedQueue *q, size_t capacity) {
    if (!q || capacity == 0) {
        return false;
    }

    q->buffer = (Task *)malloc(sizeof(Task) * capacity);
    if (!q->buffer) {
        return false;
    }

    q->capacity = capacity;
    q->head = 0;
    q->tail = 0;
    q->count = 0;
    q->shutdown = false;

    if (pthread_mutex_init(&q->mutex, NULL) != 0) {
        free(q->buffer);
        return false;
    }

    if (pthread_cond_init(&q->not_empty, NULL) != 0) {
        pthread_mutex_destroy(&q->mutex);
        free(q->buffer);
        return false;
    }

    if (pthread_cond_init(&q->not_full, NULL) != 0) {
        pthread_cond_destroy(&q->not_empty);
        pthread_mutex_destroy(&q->mutex);
        free(q->buffer);
        return false;
    }

    return true;
}

void queue_destroy(BoundedQueue *q) {
    if (!q) return;

    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);

    if (q->buffer) {
        free(q->buffer);
        q->buffer = NULL;
    }
}

bool queue_enqueue(BoundedQueue *q, Task task) {
    pthread_mutex_lock(&q->mutex);

    // Wait while queue is full and scheduler is running
    while (q->count == q->capacity && !q->shutdown) {
        pthread_cond_wait(&q->not_full, &q->mutex);
    }

    // If shutdown was requested, stop producing tasks
    if (q->shutdown) {
        pthread_mutex_unlock(&q->mutex);
        return false;
    }

    // Insert task into ring buffer
    q->buffer[q->tail] = task;
    q->tail = (q->tail + 1) % q->capacity;
    q->count++;

    // Signal waiting worker threads that a task is available
    pthread_cond_signal(&q->not_empty);

    pthread_mutex_unlock(&q->mutex);
    return true;
}

bool queue_dequeue(BoundedQueue *q, Task *out_task) {
    pthread_mutex_lock(&q->mutex);

    // Wait while queue is empty and scheduler is running
    while (q->count == 0 && !q->shutdown) {
        pthread_cond_wait(&q->not_empty, &q->mutex);
    }

    // If queue is empty and shutdown is active, exit worker
    if (q->count == 0 && q->shutdown) {
        pthread_mutex_unlock(&q->mutex);
        return false;
    }

    // Dequeue task from ring buffer
    *out_task = q->buffer[q->head];
    q->head = (q->head + 1) % q->capacity;
    q->count--;

    // Signal waiting producer threads that space is available
    pthread_cond_signal(&q->not_full);

    pthread_mutex_unlock(&q->mutex);
    return true;
}

void queue_shutdown(BoundedQueue *q) {
    pthread_mutex_lock(&q->mutex);

    q->shutdown = true;

    // Broadcast to all waiting workers and producers to re-evaluate conditions
    pthread_cond_broadcast(&q->not_empty);
    pthread_cond_broadcast(&q->not_full);

    pthread_mutex_unlock(&q->mutex);
}
