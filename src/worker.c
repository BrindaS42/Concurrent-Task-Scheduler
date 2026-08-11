#include "worker.h"
#include <stdlib.h>
#include <string.h>

bool stats_init(Stats *stats, uint64_t total_tasks) {
    if (!stats) return false;

    stats->tasks_submitted = 0;
    stats->tasks_completed = 0;
    stats->tracker_capacity = total_tasks;
    stats->duplicate_detected = false;
    stats->out_of_bounds_detected = false;
    stats->tracking_enabled = false;

    // Allocate task completion map for exact-once verification (for manageable total_tasks)
    if (total_tasks > 0 && total_tasks <= 10000000) {
        stats->task_tracker = (uint8_t *)calloc(total_tasks, sizeof(uint8_t));
        if (stats->task_tracker) {
            stats->tracking_enabled = true;
        }
    } else {
        stats->task_tracker = NULL;
    }

    return (pthread_mutex_init(&stats->mutex, NULL) == 0);
}

void stats_destroy(Stats *stats) {
    if (stats) {
        pthread_mutex_destroy(&stats->mutex);
        if (stats->task_tracker) {
            free(stats->task_tracker);
            stats->task_tracker = NULL;
        }
    }
}

void stats_record_submission(Stats *stats) {
    pthread_mutex_lock(&stats->mutex);
    stats->tasks_submitted++;
    pthread_mutex_unlock(&stats->mutex);
}

void stats_record_completion(Stats *stats, uint64_t task_id) {
    pthread_mutex_lock(&stats->mutex);
    stats->tasks_completed++;

    if (stats->tracking_enabled) {
        if (task_id < stats->tracker_capacity) {
            if (stats->task_tracker[task_id] > 0) {
                stats->duplicate_detected = true;
            }
            stats->task_tracker[task_id]++;
        } else {
            stats->out_of_bounds_detected = true;
        }
    }

    pthread_mutex_unlock(&stats->mutex);
}

bool stats_verify_exact_once(const Stats *stats, uint64_t total_tasks) {
    if (stats->tasks_submitted != total_tasks || stats->tasks_completed != total_tasks) {
        return false;
    }
    if (stats->duplicate_detected || stats->out_of_bounds_detected) {
        return false;
    }
    if (stats->tracking_enabled) {
        for (uint64_t i = 0; i < total_tasks; i++) {
            if (stats->task_tracker[i] != 1) {
                return false;
            }
        }
    }
    return true;
}

void* producer_thread(void *arg) {
    ProducerArg *parg = (ProducerArg *)arg;

    for (uint64_t i = 0; i < parg->num_tasks; i++) {
        uint64_t task_id = parg->start_id + i;
        uint64_t input_val = task_id + 1;

        Task task = task_create(task_id, input_val);

        if (!queue_enqueue(parg->queue, task)) {
            break; // Queue shut down prematurely
        }

        stats_record_submission(parg->stats);
    }

    return NULL;
}

void* worker_thread(void *arg) {
    WorkerArg *warg = (WorkerArg *)arg;
    Task task;

    while (queue_dequeue(warg->queue, &task)) {
        /*
         * IMPORTANT: Task execution happens OUTSIDE the queue lock!
         * This allows multiple workers to compute concurrently.
         */
        task_process(&task);

        warg->tasks_processed++;
        stats_record_completion(warg->stats, task.id);
    }

    return NULL;
}
