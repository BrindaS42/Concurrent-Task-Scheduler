#ifndef TASK_H
#define TASK_H

#include <stdint.h>
#include <stdbool.h>

/*
 * Task represents a unit of computation.
 *   - id: Globally unique task identifier.
 *   - input_val: Deterministic workload parameter.
 */
typedef struct {
    uint64_t id;
    uint64_t input_val;
} Task;

/*
 * Create and initialize a Task instance.
 */
Task task_create(uint64_t id, uint64_t input_val);

/*
 * Execute CPU-bound deterministic computation for the task.
 * Returns computed result. Must NOT hold queue mutex during execution.
 */
uint64_t task_process(const Task *task);

#endif /* TASK_H */
