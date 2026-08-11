#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include "queue.h"
#include "worker.h"

static void print_usage(const char *prog_name) {
    printf("Usage: %s [producers] [workers] [tasks] [queue_capacity]\n", prog_name);
    printf("Defaults:\n");
    printf("  producers:      2\n");
    printf("  workers:        4\n");
    printf("  tasks:          10000\n");
    printf("  queue_capacity: 100\n");
}

static bool parse_positive_long(const char *str, long *out_val, const char *param_name) {
    char *endptr;
    errno = 0;
    long val = strtol(str, &endptr, 10);

    if (errno != 0 || *endptr != '\0') {
        fprintf(stderr, "Error: Invalid numeric format for '%s': \"%s\"\n", param_name, str);
        return false;
    }
    if (val <= 0) {
        fprintf(stderr, "Error: '%s' must be a positive integer > 0 (got %ld)\n", param_name, val);
        return false;
    }
    *out_val = val;
    return true;
}

int main(int argc, char *argv[]) {
    long num_producers = 2;
    long num_workers = 4;
    long total_tasks = 10000;
    long queue_capacity = 100;

    if (argc > 1) {
        if (!parse_positive_long(argv[1], &num_producers, "producers")) {
            print_usage(argv[0]);
            return 1;
        }
    }
    if (argc > 2) {
        if (!parse_positive_long(argv[2], &num_workers, "workers")) {
            print_usage(argv[0]);
            return 1;
        }
    }
    if (argc > 3) {
        if (!parse_positive_long(argv[3], &total_tasks, "tasks")) {
            print_usage(argv[0]);
            return 1;
        }
    }
    if (argc > 4) {
        if (!parse_positive_long(argv[4], &queue_capacity, "queue_capacity")) {
            print_usage(argv[0]);
            return 1;
        }
    }
    if (argc > 5) {
        fprintf(stderr, "Error: Too many arguments provided.\n");
        print_usage(argv[0]);
        return 1;
    }

    if (queue_capacity > 1000000) {
        fprintf(stderr, "Error: Queue capacity is unreasonably large (> 1,000,000).\n");
        return 1;
    }

    BoundedQueue queue;
    if (!queue_init(&queue, (size_t)queue_capacity)) {
        fprintf(stderr, "Error: Failed to initialize bounded queue.\n");
        return 1;
    }

    Stats stats;
    if (!stats_init(&stats, (uint64_t)total_tasks)) {
        fprintf(stderr, "Error: Failed to initialize statistics monitor.\n");
        queue_destroy(&queue);
        return 1;
    }

    pthread_t *producers = (pthread_t *)malloc(sizeof(pthread_t) * num_producers);
    ProducerArg *pargs = (ProducerArg *)malloc(sizeof(ProducerArg) * num_producers);

    pthread_t *workers = (pthread_t *)malloc(sizeof(pthread_t) * num_workers);
    WorkerArg *wargs = (WorkerArg *)malloc(sizeof(WorkerArg) * num_workers);

    if (!producers || !pargs || !workers || !wargs) {
        fprintf(stderr, "Error: Failed to allocate thread memory structures.\n");
        free(producers);
        free(pargs);
        free(workers);
        free(wargs);
        stats_destroy(&stats);
        queue_destroy(&queue);
        return 1;
    }

    struct timespec start_time, end_time;
    clock_gettime(CLOCK_MONOTONIC, &start_time);

    // Launch worker threads
    for (long i = 0; i < num_workers; i++) {
        wargs[i].queue = &queue;
        wargs[i].stats = &stats;
        wargs[i].worker_id = (int)i;
        wargs[i].tasks_processed = 0;

        if (pthread_create(&workers[i], NULL, worker_thread, &wargs[i]) != 0) {
            fprintf(stderr, "Error: Failed to create worker thread %ld\n", i);
            queue_shutdown(&queue);
            break;
        }
    }

    // Distribute task ID ranges deterministically among producers
    long base_tasks = total_tasks / num_producers;
    long remainder = total_tasks % num_producers;
    uint64_t current_id = 0;

    for (long i = 0; i < num_producers; i++) {
        long task_count = base_tasks + (i < remainder ? 1 : 0);

        pargs[i].queue = &queue;
        pargs[i].stats = &stats;
        pargs[i].producer_id = (int)i;
        pargs[i].start_id = current_id;
        pargs[i].num_tasks = (uint64_t)task_count;

        current_id += (uint64_t)task_count;

        if (pthread_create(&producers[i], NULL, producer_thread, &pargs[i]) != 0) {
            fprintf(stderr, "Error: Failed to create producer thread %ld\n", i);
            break;
        }
    }

    // 1. All producers finish producing tasks
    for (long i = 0; i < num_producers; i++) {
        pthread_join(producers[i], NULL);
    }

    // 2. Scheduler signals shutdown (awakens waiting workers)
    queue_shutdown(&queue);

    // 3. Workers process remaining queued tasks and terminate cleanly
    for (long i = 0; i < num_workers; i++) {
        pthread_join(workers[i], NULL);
    }

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    double elapsed_ms = (end_time.tv_sec - start_time.tv_sec) * 1000.0 +
                        (end_time.tv_nsec - start_time.tv_nsec) / 1000000.0;

    printf("\nConcurrent Task Scheduler\n");
    printf("-------------------------\n");
    printf("Producers:       %ld\n", num_producers);
    printf("Workers:         %ld\n", num_workers);
    printf("Tasks:           %ld\n", total_tasks);
    printf("Queue Capacity:  %ld\n\n", queue_capacity);

    printf("Tasks Submitted: %llu\n", (unsigned long long)stats.tasks_submitted);
    printf("Tasks Completed: %llu\n\n", (unsigned long long)stats.tasks_completed);

    printf("Execution Time:  %.2f ms\n\n", elapsed_ms);

    bool exact_once_correct = stats_verify_exact_once(&stats, (uint64_t)total_tasks);

    if (!exact_once_correct) {
        fprintf(stderr, "ERROR: Task correctness verification failed!\n");
        fprintf(stderr, "Submitted: %llu, Completed: %llu, Expected: %ld\n",
                (unsigned long long)stats.tasks_submitted,
                (unsigned long long)stats.tasks_completed,
                total_tasks);
        if (stats.duplicate_detected) {
            fprintf(stderr, "Reason: Duplicate task ID processing detected.\n");
        }
        if (stats.out_of_bounds_detected) {
            fprintf(stderr, "Reason: Out of bounds task ID detected.\n");
        }
    } else {
        printf("Verification:    SUCCESS (All %ld tasks produced & executed EXACTLY ONCE)\n", total_tasks);
    }

    // Cleanup resources
    free(producers);
    free(pargs);
    free(workers);
    free(wargs);
    stats_destroy(&stats);
    queue_destroy(&queue);

    return exact_once_correct ? 0 : 1;
}
