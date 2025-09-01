#include "thread_pool.hpp"
#include <iostream>
#include <algorithm>
#include <sstream>

namespace threadpool {

// Constructor
ThreadPool::ThreadPool(size_t num_workers, size_t max_queue_size)
    : num_workers_(num_workers)
    , task_queue_(max_queue_size)
    , is_running_(false)
    , shutdown_requested_(false) {
    
    // Validate worker count
    if (num_workers == 0) {
        num_workers_ = std::thread::hardware_concurrency();
        if (num_workers_ == 0) {
            num_workers_ = 4;  // Fallback to 4 if hardware_concurrency fails
        }
    }
    
    // Initialize metrics
    metrics_.total_tasks_submitted = 0;
    metrics_.total_tasks_completed = 0;
    metrics_.total_tasks_failed = 0;
    metrics_.avg_task_time = std::chrono::microseconds(0);
    
    // Workers will be created when start() is called
    // This constructor just sets up the configuration
}

// Destructor - ensures clean shutdown
ThreadPool::~ThreadPool() {
    // If pool is still running, stop it
    if (is_running_) {
        stop();
    }
    
    // Workers are automatically cleaned up by unique_ptr destructors
}

// Start the thread pool
void ThreadPool::start() {
    // Check if already running
    if (is_running_) {
        return; // Already started
    }
    
    // Reset shutdown flag
    shutdown_requested_ = false;
    
    // Create and start all worker threads
    create_workers();
    
    // Mark pool as running
    is_running_ = true;
    
    std::cout << "ThreadPool started with " << num_workers_ << " workers" << std::endl;
}

// Stop the thread pool gracefully
void ThreadPool::stop() {
    // Check if already stopped
    if (!is_running_) {
        return; // Already stopped
    }
    
    // Set shutdown flag
    shutdown_requested_ = true;
    
    // Stop all worker threads
    stop_workers();
    
    // Mark pool as stopped
    is_running_ = false;
    
    std::cout << "ThreadPool stopped gracefully" << std::endl;
}

// Stop the thread pool immediately
void ThreadPool::stop_immediate() {
    // Check if already stopped
    if (!is_running_) {
        return; // Already stopped
    }
    
    // Set shutdown flag
    shutdown_requested_ = true;
    
    // Stop all workers immediately
    for (auto& worker : workers_) {
        if (worker) {
            worker->stop_immediate();
        }
    }
    
    // Mark pool as stopped
    is_running_ = false;
    
    std::cout << "ThreadPool stopped immediately" << std::endl;
}

// Submit a task to the thread pool (backward compatibility)
bool ThreadPool::submit(TaskFunction task) {
    return submit(std::move(task), TaskPriority::NORMAL);
}

// Submit a task with priority to the thread pool
bool ThreadPool::submit(TaskFunction task, TaskPriority priority) {
    // Check if pool is running
    if (!is_running_ || shutdown_requested_) {
        return false; // Can't submit to stopped pool
    }
    
    // Add task to queue
    bool success = task_queue_.push_task(std::move(task), priority);
    
    if (success) {
        // Update metrics
        std::lock_guard<std::mutex> lock(metrics_mutex_);
        metrics_.total_tasks_submitted++;
        metrics_.tasks_by_priority[priority]++;
    } else {
        // Queue is full
        std::cerr << "Warning: Task queue is full, task rejected" << std::endl;
    }
    
    return success;
}

// Submit a task with dependencies to the thread pool
size_t ThreadPool::submit_with_dependencies(TaskFunction task, 
                                           const std::vector<size_t>& dependencies,
                                           TaskPriority priority) {
    // Check if pool is running
    if (!is_running_ || shutdown_requested_) {
        return 0; // Can't submit to stopped pool
    }
    
    // Add task to queue with dependencies
    bool success = task_queue_.push_task_with_dependencies(std::move(task), dependencies, priority);
    
    if (success) {
        // Update metrics
        std::lock_guard<std::mutex> lock(metrics_mutex_);
        metrics_.total_tasks_submitted++;
        metrics_.tasks_by_priority[priority]++;
        
        // Return the task ID (we need to get this from the queue)
        // For now, return a non-zero value to indicate success
        return 1; // TODO: Return actual task ID
    } else {
        // Queue is full or cycle detected
        std::cerr << "Warning: Task submission failed (queue full or cycle detected)" << std::endl;
        return 0;
    }
}

// Mark a task as completed
void ThreadPool::mark_task_completed(size_t task_id) {
    task_queue_.mark_task_completed(task_id);
    
    // Update metrics
    update_metrics_(task_id, true);
}

// Wait for a specific task to complete
bool ThreadPool::wait_for_task(size_t task_id, std::chrono::milliseconds timeout) {
    if (!is_running_) {
        return false; // Pool not running
    }
    
    auto start_time = std::chrono::steady_clock::now();
    
    while (true) {
        // Check if task is completed
        auto stats = task_queue_.get_stats();
        if (stats.completed_tasks > 0) {
            // TODO: Check if specific task is completed
            return true;
        }
        
        // Check timeout
        if (timeout.count() > 0) {
            auto elapsed = std::chrono::steady_clock::now() - start_time;
            if (elapsed >= timeout) {
                return false; // Timeout
            }
        }
        
        // Small delay to avoid busy waiting
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

// Check if thread pool is running
bool ThreadPool::is_running() const {
    return is_running_;
}

// Get number of worker threads
size_t ThreadPool::get_worker_count() const {
    return workers_.size();
}

// Get current queue size
size_t ThreadPool::get_queue_size() const {
    return task_queue_.size();
}

// Get total tasks processed by all workers
size_t ThreadPool::get_total_tasks_processed() const {
    size_t total = 0;
    
    // Sum up tasks processed by all workers
    for (const auto& worker : workers_) {
        if (worker) {
            total += worker->get_tasks_processed();
        }
    }
    
    return total;
}

// Get total exceptions caught by all workers
size_t ThreadPool::get_total_exceptions_caught() const {
    size_t total = 0;
    
    // Sum up exceptions caught by all workers
    for (const auto& worker : workers_) {
        if (worker) {
            total += worker->get_exceptions_caught();
        }
    }
    
    return total;
}

// Get worker status information
std::vector<std::string> ThreadPool::get_worker_status() const {
    std::vector<std::string> status;
    status.reserve(workers_.size());
    
    // Get status from each worker
    for (size_t i = 0; i < workers_.size(); ++i) {
        if (workers_[i]) {
            std::ostringstream oss;
            oss << "Worker " << i << ": ";
            
            // Get worker status
            auto worker_status = workers_[i]->get_status();
            switch (worker_status) {
                case WorkerThread::Status::IDLE:
                    oss << "IDLE";
                    break;
                case WorkerThread::Status::BUSY:
                    oss << "BUSY";
                    break;
                case WorkerThread::Status::STOPPED:
                    oss << "STOPPED";
                    break;
            }
            
            oss << " (Tasks: " << workers_[i]->get_tasks_processed() 
                << ", Exceptions: " << workers_[i]->get_exceptions_caught() << ")";
            
            status.push_back(oss.str());
        }
    }
    
    return status;
}

// Wait for all pending tasks to complete
void ThreadPool::wait_for_all_tasks() {
    if (!is_running_) {
        return; // Pool not running
    }
    
    // Wait until queue is empty and all workers are idle
    while (!task_queue_.empty() || !all_workers_idle()) {
        // Small delay to avoid busy waiting
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    
    std::cout << "All tasks completed" << std::endl;
}

// Get queue statistics
TaskQueue::QueueStats ThreadPool::get_queue_stats() const {
    return task_queue_.get_stats();
}

// Check if dependency graph has cycles
bool ThreadPool::has_cycles() const {
    return task_queue_.has_cycles();
}

// Get performance metrics
ThreadPool::PerformanceMetrics ThreadPool::get_performance_metrics() const {
    std::lock_guard<std::mutex> lock(metrics_mutex_);
    return metrics_;
}

// Private helper methods

// Create and start all worker threads
void ThreadPool::create_workers() {
    // Clear any existing workers
    workers_.clear();
    
    // Create new worker threads
    for (size_t i = 0; i < num_workers_; ++i) {
        // Create unique_ptr to WorkerThread
        auto worker = std::make_unique<WorkerThread>(i, task_queue_);
        
        // Start the worker
        worker->start();
        
        // Add to workers collection
        workers_.push_back(std::move(worker));
    }
    
    std::cout << "Created " << num_workers_ << " worker threads" << std::endl;
}

// Stop all worker threads
void ThreadPool::stop_workers() {
    // Stop each worker gracefully
    for (auto& worker : workers_) {
        if (worker) {
            worker->stop();
        }
    }
    
    // Clear the workers collection
    workers_.clear();
    
    std::cout << "Stopped all worker threads" << std::endl;
}

// Check if all workers are idle
bool ThreadPool::all_workers_idle() const {
    // Check if all workers are in IDLE status
    for (const auto& worker : workers_) {
        if (worker && worker->get_status() != WorkerThread::Status::IDLE) {
            return false; // Found a busy worker
        }
    }
    
    return true; // All workers are idle
}

// Update performance metrics
void ThreadPool::update_metrics_(size_t task_id, bool success) {
    std::lock_guard<std::mutex> lock(metrics_mutex_);
    
    if (success) {
        metrics_.total_tasks_completed++;
    } else {
        metrics_.total_tasks_failed++;
    }
    
    // TODO: Update average task time
    // This would require tracking task start/end times
}

} // namespace threadpool
