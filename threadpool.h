/** ThreadPool
 * (C) Madura. A
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <atomic>
#include <functional>
#include <thread>
#include <vector>

#include "runnable.h"

namespace vrok {
class ThreadPool {
private:
    struct ThreadData {
        int thread_id;
        std::vector<std::vector<Runnable *>> *runnables;
        std::atomic<bool> work;
    };
    std::vector<std::thread *> _threads;
    std::vector<std::vector<Runnable *>> _runnables;
    std::vector<ThreadData *> _thread_data;

public:
    // the container type,
    // Dedicated - only work on a dedicated thread
    // Any - work on any idling thread
    enum SchedMode { Dedicated, Any };
    // Best - wake up as soon as possible
    // Lazy - schedule in to a free thread, if not run
    // for along time (>5 sec) schedule in to a new
    // thread
    enum WakeUpMode { Best, Lazy };
    ThreadPool(size_t thread_count);
    bool RegisterWork(size_t thread_id, Runnable *runnable);
    void StopThreads();
    void CreateThreads();
    void JoinThreads();
    ~ThreadPool();

    static void Work(ThreadData *th);
};
}
