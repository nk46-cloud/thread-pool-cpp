#ifndef WORKER_THREAD_HPP
#define WORKER_THREAD_HPP

#include "task_queue.hpp"
#include <thread>
#include <atomic>
#include <functional>
#include <string>

namespace threadpool {

class WorkerThread {
public:
    using Task = threadpool::Task;
    using Status = enum class Status { IDLE, BUSY, STOPPED };
    
    explicit WorkerThread(size_t id, TaskQueue& task_queue);
    ~WorkerThread();
    
    WorkerThread(const WorkerThread&) = delete;
    WorkerThread& operator=(const WorkerThread&) = delete;
    WorkerThread(WorkerThread&&) = delete;
    WorkerThread& operator=(WorkerThread&&) = delete;
    
    void start();
    void stop();
    void stop_immediate();
    
    bool is_running() const;
    Status get_status() const;
    size_t get_id() const;
    size_t get_tasks_processed() const;
    size_t get_exceptions_caught() const;

private:
    size_t id_;
    TaskQueue& task_queue_;
    std::thread thread_;
    std::atomic<bool> stop_requested_;
    std::atomic<bool> is_running_;
    std::atomic<Status> status_;
    std::atomic<size_t> tasks_processed_;
    std::atomic<size_t> exceptions_caught_;
    
    void worker_loop();
    void execute_task(Task& task);
    void set_status(Status new_status);
};

} // namespace threadpool

#endif // WORKER_THREAD_HPP
