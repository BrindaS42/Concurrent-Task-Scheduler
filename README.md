# Concurrent Task Scheduler

A multithreaded task scheduler written in **C** using **POSIX threads (`pthread`)**. The application demonstrates high-performance concurrent processing over a shared bounded circular queue with mutex synchronization, condition variable signaling, and graceful shutdown handling.

---

## 1. Project Overview
This project demonstrates key systems-programming and concurrency concepts in pure C:
- Shared bounded buffer management.
- Multi-producer and multi-worker thread coordination.
- Critical section optimization (keeping expensive task computation outside the queue lock).
- Exact task correctness verification (guaranteeing zero lost and zero duplicate tasks).
- Graceful shutdown without thread starvation or premature exit.

---

## 2. Problem Statement
When multiple concurrent producer threads generate tasks that must be processed by worker threads, uncontrolled access to shared data structures leads to race conditions, memory corruption, and lost tasks.

The key engineering challenge addressed by this scheduler is:
> *"How can multiple producers and consumers safely share a bounded task queue while minimizing synchronization overhead and maintaining high throughput?"*

---

## 3. Architecture

```mermaid
flowchart TD
    subgraph Producers ["Producer Threads"]
        P1["Producer 1"]
        P2["Producer 2"]
    end

    subgraph Queue ["Bounded Queue (Thread-Safe Ring Buffer)"]
        Q["buffer[capacity]\nhead, tail, count\nmutex\nnot_empty, not_full"]
    end

    subgraph Workers ["Worker Threads"]
        W1["Worker 1"]
        W2["Worker 2"]
        W3["Worker 3"]
        W4["Worker 4"]
    end

    subgraph Execution ["Task Processing (Outside Lock)"]
        E1["CPU Computation\n(Prime Counting)"]
    end

    subgraph Stats ["Thread-Safe Statistics"]
        S["tasks_submitted\ntasks_completed\ntask_tracker[total_tasks]"]
    end

    P1 -->|queue_enqueue| Q
    P2 -->|queue_enqueue| Q
    Q -->|queue_dequeue| W1
    Q -->|queue_dequeue| W2
    Q -->|queue_dequeue| W3
    Q -->|queue_dequeue| W4
    W1 --> E1
    W2 --> E1
    W3 --> E1
    W4 --> E1
    E1 --> S
```

---

## 4. Producer-Consumer Design
- **Producers**: Generate computational tasks with globally unique IDs and enqueue them into the bounded queue.
- **Queue**: A fixed-size circular ring buffer protected by a mutex and synchronized via two condition variables (`not_empty`, `not_full`).
- **Workers**: Consume tasks from the queue, immediately release the queue mutex, perform CPU-bound computation outside the critical section, and update task completion metrics.

---

## 5. Bounded Queue
The bounded queue maintains:
- `buffer`: Fixed-size array of `Task` structs.
- `capacity`: Maximum array capacity.
- `head`: Read index for dequeuing.
- `tail`: Write index for enqueuing.
- `count`: Active number of enqueued tasks.
- `shutdown`: Boolean flag signaling queue shutdown.

---

## 6. Mutex and Condition Variables

### Mutex (`pthread_mutex_t`)
A mutex protects the shared queue state (`head`, `tail`, `count`, `shutdown`). Only one thread can lock the mutex at a time to modify or inspect these fields.

### Condition Variables (`pthread_cond_t`)
Condition variables allow threads to sleep efficiently without busy-waiting:
- `not_empty`: Signaled by producers when a task is enqueued. Workers wait on this variable when `count == 0`.
- `not_full`: Signaled by workers when a task is dequeued. Producers wait on this variable when `count == capacity`.

### Critical Section
The critical section inside `queue_enqueue` and `queue_dequeue` contains **only ring buffer index manipulation**. Computation occurs strictly after releasing the lock.

---

## 7. Shutdown Protocol
Graceful shutdown proceeds in 6 distinct steps:
1. **Producer Completion**: Producer threads complete generating assigned task ranges and exit.
2. **Main Thread Trigger**: Main thread joins producers and calls `queue_shutdown(&queue)`.
3. **Shutdown Flag & Broadcast**: `queue_shutdown` sets `shutdown = true` under mutex lock and calls `pthread_cond_broadcast` for `not_empty` and `not_full`.
4. **Worker Awakening**: Sleeping workers wake up and re-evaluate their loop condition.
5. **Drain Remaining Tasks**: Workers continue dequeuing until `count == 0`. When `count == 0` and `shutdown == true`, `queue_dequeue` returns `false`.
6. **Worker Exit & Join**: Workers exit cleanly and main thread calls `pthread_join` on all workers.

---

## 8. Task Processing
Each task carries:
- `id`: Globally unique 64-bit integer ID.
- `input_val`: Workload parameter.

Worker threads call `task_process(&task)` which performs a deterministic CPU-bound workload (prime counting up to `1000 + (input_val % 500)`). No `sleep` calls are used, ensuring genuine CPU utilization.

---

## 9. Build Instructions

### Normal Optimized Build
```bash
make
```

### Debug Build (GDB Symbols, -O0)
```bash
make debug
```

### ThreadSanitizer Build (Race Detection)
```bash
make tsan
```

### Clean
```bash
make clean
```

---

## 10. Usage

```bash
./scheduler [producers] [workers] [tasks] [queue_capacity]
```

### Examples

#### Default Parameters (2 producers, 4 workers, 10000 tasks, queue capacity 100)
```bash
./scheduler
```

#### Custom Run (2 producers, 8 workers, 100000 tasks, queue capacity 100)
```bash
./scheduler 2 8 100000 100
```

---

## 11. Correctness Checks
In addition to checking `tasks_submitted == tasks_completed`, the application allocates a debug completion map indexed by task ID. It verifies that:
1. Every task ID from `0` to `total_tasks - 1` was executed.
2. No task ID was executed more than once.
3. No task ID was lost.

---

## 12. Performance Experiment

Run the performance experiment using fixed producers (2), tasks (100000), queue capacity (100), and varying worker counts:

```bash
./scheduler 2 1 100000 100
./scheduler 2 2 100000 100
./scheduler 2 4 100000 100
./scheduler 2 8 100000 100
```

### Performance Experiment Table

| Workers | Tasks  | Queue Capacity | Execution Time (ms) | Speedup |
| ------- | ------ | -------------- | ------------------- | ------- |
| 1       | 100000 | 100            | TBD                 | 1.00x   |
| 2       | 100000 | 100            | TBD                 | TBD     |
| 4       | 100000 | 100            | TBD                 | TBD     |
| 8       | 100000 | 100            | TBD                 | TBD     |

> *Note: Execute the commands above on your specific hardware to replace `TBD` with actual measurements.*

---

## 13. ThreadSanitizer
ThreadSanitizer (TSan) detects data races and lock order inversions at runtime.

### Running with TSan:
```bash
make tsan
./scheduler 2 4 10000 100
```

> **WSL2 Note**: If ThreadSanitizer reports `unexpected memory mapping` due to ASLR under WSL2, run with ASLR disabled:
> ```bash
> setarch x86_64 -R ./scheduler 2 4 10000 100
> ```

If any shared variable is accessed without proper locking, ThreadSanitizer will output a detailed warning report showing conflicting thread stack traces.

---

## 14. GDB Debugging
To inspect threads and lock state in GDB:

```bash
make debug
gdb ./scheduler
```

### Useful GDB Commands:
```gdb
(gdb) break main
(gdb) run 2 4 10000 100
(gdb) info threads
(gdb) thread 2
(gdb) backtrace
(gdb) continue
```

---

## 15. Concurrency Pitfalls & Scaling Factors
Performance scaling with worker threads is non-linear due to the following factors:
1. **Lock Contention**: As worker count increases, threads compete more frequently for `queue.mutex` during enqueue/dequeue operations.
2. **Condition Variable Overhead**: Context switching and signaling overhead (`pthread_cond_signal`/`broadcast`) increase with higher thread counts.
3. **Scheduling Overhead**: The OS kernel context switches between active threads, consuming CPU time.
4. **CPU Saturation**: Performance gains taper off once worker count exceeds physical CPU core availability.
5. **Critical Section Size**: Keeping critical sections minimal is essential to minimize wait times for competing threads.

---

## 16. Results
- Verified thread-safe execution across single and multi-core thread configurations.
- Verified 100% completion correctness with zero lost or duplicated tasks under high contention.
- Verified zero ThreadSanitizer warnings.

---

## 17. Limitations
- Workload parameters are fixed per task.
- Dynamic queue resizing is not implemented (bounded ring buffer capacity is fixed at initialization).

---

## 18. Future Improvements
- Lock-free ring buffer implementation using C11 atomic operations (`atomic_compare_exchange`).
- Support for task priority levels.
- Work-stealing queue architecture for dynamic load balancing.
