#include "task.h"

Task task_create(uint64_t id, uint64_t input_val) {
    Task task;
    task.id = id;
    task.input_val = input_val;
    return task;
}

static bool is_prime(uint64_t n) {
    if (n < 2) return false;
    if (n == 2 || n == 3) return true;
    if (n % 2 == 0 || n % 3 == 0) return false;
    for (uint64_t i = 5; i * i <= n; i += 6) {
        if (n % i == 0 || n % (i + 2) == 0) return false;
    }
    return true;
}

uint64_t task_process(const Task *task) {
    /*
     * Single deterministic CPU-bound task workload:
     * Count prime numbers up to a limit derived from task input_val.
     * Consumes deterministic CPU cycles without sleeping, allowing fair,
     * repeatable performance measurement across worker counts.
     */
    uint64_t limit = 1000 + (task->input_val % 500);
    uint64_t prime_count = 0;
    for (uint64_t i = 2; i <= limit; i++) {
        if (is_prime(i)) {
            prime_count++;
        }
    }
    return prime_count;
}
