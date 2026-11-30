/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief Minimal fixed-size thread pool (header-only).
 *
 * Submit any callable via enqueue(); the returned std::future yields the
 * result. The pool is joined in the destructor: pending tasks are drained
 * before workers exit. Used by the line-scan profile pipeline to run the
 * "persist CSV" pending functions off the measurement thread.
 */

#ifndef __WOLIF_CENTER_CONTROL_UTIL_THREAD_POOL_H__
#define __WOLIF_CENTER_CONTROL_UTIL_THREAD_POOL_H__

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace wolif {
namespace util {

class ThreadPool {
public:
    explicit ThreadPool(size_t workers = 0) {
        if (workers == 0) {
            unsigned int hw = std::thread::hardware_concurrency();
            workers = hw > 2 ? (hw / 2) : 2u;
        }
        workers_ = std::max<size_t>(1u, workers);
        for (size_t i = 0; i < workers_; ++i)
            threads_.emplace_back([this] { workerLoop(); });
    }

    ~ThreadPool() {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            stop_ = true;
        }
        cv_.notify_all();
        for (auto& t : threads_)
            if (t.joinable()) t.join();
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    /// @brief Submit a callable; returns a future to its result.
    template<typename F, typename... Args,
             typename R = std::invoke_result_t<F&&, Args&&...>>
    std::future<R> enqueue(F&& f, Args&&... args) {
        auto task = std::make_shared<std::packaged_task<R()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...));
        std::future<R> res = task->get_future();
        {
            std::lock_guard<std::mutex> lk(mtx_);
            if (stop_) throw std::runtime_error("enqueue on stopped ThreadPool");
            queue_.emplace_back([task] { (*task)(); });
        }
        cv_.notify_one();
        return res;
    }

    /// @brief Number of worker threads.
    size_t size() const { return workers_; }

private:
    void workerLoop() {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lk(mtx_);
                cv_.wait(lk, [this] { return stop_ || !queue_.empty(); });
                if (stop_ && queue_.empty()) return;
                job = std::move(queue_.front());
                queue_.pop_front();
            }
            job();
        }
    }

    std::vector<std::thread> threads_;
    std::deque<std::function<void()>> queue_;
    std::mutex mtx_;
    std::condition_variable cv_;
    bool stop_ = false;
    size_t workers_ = 0;
};

} // namespace util
} // namespace wolif

#endif // __WOLIF_CENTER_CONTROL_UTIL_THREAD_POOL_H__
