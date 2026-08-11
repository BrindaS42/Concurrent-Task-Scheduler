#ifndef WORKER_H
#define WORKER_H

#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>
#include "queue.h"

/*
 * Stats tracks system metrics and task ID completion correctness.
 */
typedef struct {
    pthread_mutex_t mutex;
    uint64_t tasks_submitted;
    uint64_t tasks_completed;
    uint8_t *task_tracker;       // Array indexed by task ID to track execution count
    uint64_t tracker_capacity;   // Size of tracker array (total expected tasks)
    bool tracking_enabled;       // True if tracking array allocated successfully
    bool duplicate_detected;     // True if any task ID was executed > 1 time
    bool out_of_bounds_detected; // True if any task ID was >= tracker_capacity
} Stats;

/*
 * Initialize thread-safe statistics tracker and task completion map.
 */
bool stats_init(Stats *stats, uint64_t total_tasks);

/*
 * Destroy statistics tracker and free completion map.
 */
void stats_destroy(Stats *stats);

/*
 * Record task submission.
 */
void stats_record_submission(Stats *stats);

/*
 * Record task completion and update completion tracking map.
 */
void stats_record_completion(Stats *stats, uint64_t task_id);

/*
 * Verify that submitted == completed AND every task ID 0..total_tasks-1 was
 * processed EXACTLY ONCE.
 */
bool stats_verify_exact_once(const Stats *stats, uint64_t total_tasks);

/*
 * ProducerArg encapsulates arguments for a producer thread.
 */
typedef struct {
    BoundedQueue *queue;
    uint64_t start_id;
    uint64_t num_tasks;
    Stats *stats;
    int producer_id;
} ProducerArg;

/*
 * WorkerArg encapsulates arguments for a worker thread.
 */
typedef struct {
    BoundedQueue *queue;
    Stats *stats;
    int worker_id;
    uint64_t tasks_processed;
} WorkerArg;

/*
 * Producer thread routine.
 */
void* producer_thread(void *arg);

/*
 * Worker thread routine.
 */
void* worker_thread(void *arg);

#endif /* WORKER_H */
