#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include "task_queue.hpp"
#include "worker_thread.hpp"
#include <vector>
#include <memory>
#include <functional>
#include <atomic>
#include <string>

namespace threadpool {

class ThreadPool {
public:
    using Task = threadpool::Task;
    using TaskFunction = TaskQueue::TaskFunction;
    using TaskPriority = threadpool::TaskPriority;
    using WorkerPtr = std::unique_ptr<WorkerThread>;
    
    explicit ThreadPool(size_t num_workers = std::thread::hardware_concurrency(), 
                       size_t max_queue_size = 0);
    ~ThreadPool();
    
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    ThreadPool(ThreadPool&&) = delete;
    ThreadPool& operator=(ThreadPool&&) = delete;
    
    void start();
    void stop();
    void stop_immediate();
    
    bool submit(TaskFunction task);
    bool submit(TaskFunction task, TaskPriority priority);
    size_t submit_with_dependencies(TaskFunction task, 
                                   const std::vector<size_t>& dependencies,
                                   TaskPriority priority = TaskPriority::NORMAL);
    
    void mark_task_completed(size_t task_id);
    bool wait_for_task(size_t task_id, std::chrono::milliseconds timeout = std::chrono::milliseconds(0));
    
    bool is_running() const;
    size_t get_worker_count() const;
    size_t get_queue_size() const;
    size_t get_total_tasks_processed() const;
    size_t get_total_exceptions_caught() const;
    std::vector<std::string> get_worker_status() const;
    void wait_for_all_tasks();
    TaskQueue::QueueStats get_queue_stats() const;
    bool has_cycles() const;
    
    struct PerformanceMetrics {
        size_t total_tasks_submitted;
        size_t total_tasks_completed;
        size_t total_tasks_failed;
        std::chrono::microseconds avg_task_time;
        std::unordered_map<TaskPriority, size_t> tasks_by_priority;
    };
    
    PerformanceMetrics get_performance_metrics() const;

private:
    size_t num_workers_;
    TaskQueue task_queue_;
    std::vector<WorkerPtr> workers_;
    std::atomic<bool> is_running_;
    std::atomic<bool> shutdown_requested_;
    
    mutable std::mutex metrics_mutex_;
    PerformanceMetrics metrics_;
    
    void create_workers();
    void stop_workers();
    bool all_workers_idle() const;
    void update_metrics_(size_t task_id, bool success);
};

} // namespace threadpool

#endif // THREAD_POOL_HPP
