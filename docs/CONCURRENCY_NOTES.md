# Concurrency Notes & Key Concepts

This document provides a beginner-friendly overview of core concurrency concepts implemented in the **Concurrent Task Scheduler**.

---

## 1. What is a Mutex?
A **Mutex** (*Mutual Exclusion object*) is a synchronization primitive used to prevent multiple threads from concurrently accessing a shared resource. 

- Only **one thread** can hold a mutex at any given time.
- When a thread locks a mutex (`pthread_mutex_lock`), any other thread trying to lock it will be blocked (put to sleep) until the holding thread unlocks it (`pthread_mutex_unlock`).

In this project, a mutex (`BoundedQueue.mutex`) ensures that only one thread modifies the bounded queue's head, tail, and count pointers at a time.

---

## 2. What is a Condition Variable?
A **Condition Variable** (`pthread_cond_t`) is a signaling mechanism that lets threads sleep until a specific condition becomes true, avoiding wasteful CPU polling.

- Instead of spinning in a loop (`while (empty) { /* waste CPU */ }`), a thread calls `pthread_cond_wait(&cond, &mutex)`.
- `pthread_cond_wait` atomically unlocks the mutex and puts the calling thread to sleep.
- When another thread modifies the shared state (e.g. enqueues a task), it calls `pthread_cond_signal(&cond)` or `pthread_cond_broadcast(&cond)` to wake waiting threads.

In our scheduler:
- `not_empty`: Signals workers when a task is available in the queue.
- `not_full`: Signals producers when free space is available in the queue.

---

## 3. Why Does the Queue Need a Mutex?
The circular queue is stored in shared memory accessible by all producer and worker threads.

If two threads enqueue or dequeue simultaneously without a mutex:
1. Both might read the same `head` or `tail` index.
2. Both might write to the same buffer slot, corrupting task data.
3. Incrementing/decrementing `count` (`count++` or `count--`) is **not atomic** at the CPU instruction level (it involves read-modify-write). Concurrent modifications lead to lost updates and inconsistent queue state.

---

## 4. Why Do Condition Variables Use a `while` Loop?
When waiting on a condition variable, you must always wrap `pthread_cond_wait` in a `while` loop, not an `if` statement:

```c
// CORRECT:
while (q->count == 0 && !q->shutdown) {
    pthread_cond_wait(&q->not_empty, &q->mutex);
}

// INCORRECT:
if (q->count == 0 && !q->shutdown) {
    pthread_cond_wait(&q->not_empty, &q->mutex);
}
```

### Reasons:
1. **Spurious Wakeups**: POSIX standard allows condition variables to wake up without explicit signals due to OS kernel implementation details.
2. **Multiple Competitors**: If `pthread_cond_broadcast` wakes up 4 worker threads when only 1 task was added, the first thread to re-acquire the mutex takes the task. The remaining 3 threads wake up to an empty queue. The `while` loop re-checks `q->count` and puts them back to sleep safely.

---

## 5. What Does a Race Condition Look Like?
A **Race Condition** occurs when the outcome of a program depends on non-deterministic thread scheduling order because shared memory is modified without proper synchronization.

### Example in Queue:
Suppose `count = 1` and two workers call `queue_dequeue` without a mutex:
- **Worker 1** checks `count > 0` (True).
- **Worker 2** checks `count > 0` (True, before Worker 1 decrements it).
- **Worker 1** reads `buffer[head]`, sets `count = 0`.
- **Worker 2** reads `buffer[head]`, getting a duplicate or garbage task!
- Both decrement `count`, causing queue underflow (`count = -1` or `UINT64_MAX`).

---

## 6. What Does Deadlock Mean?
A **Deadlock** occurs when two or more threads are blocked forever, each waiting for a resource held by the other.

### Classic Example:
- Thread A holds Mutex 1 and waits for Mutex 2.
- Thread B holds Mutex 2 and waits for Mutex 1.
- Neither thread can proceed.

### In Bounded Queues:
Deadlock can happen if a producer holds the queue mutex while performing long CPU work or sleeping, preventing workers from acquiring the mutex to dequeue tasks and free queue slots.

---

## 7. Why Task Processing Happens OUTSIDE the Queue Lock
The dequeue logic releases the queue mutex before running `task_process(&task)`:

```c
// Inside queue_dequeue:
*out_task = q->buffer[q->head];
q->count--;
pthread_mutex_unlock(&q->mutex); // RELEASE LOCK FIRST!

// In worker thread:
task_process(&task); // PROCESS OUTSIDE LOCK!
```

### Why This Matters:
- The queue mutex only protects queue state array indexing (`head`, `tail`, `count`).
- If a worker executed heavy CPU work while holding the mutex, all other workers and producers would block waiting for that single worker to finish.
- Releasing the lock before task processing allows **all worker threads to execute CPU tasks simultaneously in parallel**, achieving actual multi-core speedup.

---

## 8. How Graceful Shutdown Works
When producers finish submitting all tasks:
1. The main thread calls `queue_shutdown(&queue)`.
2. `queue_shutdown` acquires the queue mutex, sets `shutdown = true`, and calls `pthread_cond_broadcast(&not_empty)` and `pthread_cond_broadcast(&not_full)`.
3. Workers currently sleeping in `pthread_cond_wait` wake up, re-acquire mutex, see `shutdown == true`, but continue processing remaining queued tasks until `q->count == 0`.
4. When `q->count == 0 && q->shutdown == true`, `queue_dequeue` returns `false`, signaling the worker thread to exit cleanly.
5. Zero tasks are lost or discarded.

---

## 9. What `pthread_join` Does
`pthread_join(pthread_t thread, void **retval)` blocks the calling thread (main thread) until the target thread terminates.

- Ensures main thread does not destroy shared queue resources or exit the program while worker/producer threads are still running.
- Allows harvesting thread return values and guarantees clean resource cleanup.
