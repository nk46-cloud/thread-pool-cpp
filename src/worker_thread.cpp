#include "worker_thread.hpp"
#include <iostream>
#include <chrono>

namespace threadpool {

// Constructor
WorkerThread::WorkerThread(size_t id, TaskQueue& task_queue)
    : id_(id)
    , task_queue_(task_queue)
    , stop_requested_(false)
    , is_running_(false)
    , status_(Status::STOPPED)
    , tasks_processed_(0)
    , exceptions_caught_(0) {
    
    // Worker is created but not started yet
    // All atomic variables are properly initialized
}

// Destructor - ensures clean shutdown
WorkerThread::~WorkerThread() {
    // If thread is still running, stop it
    if (is_running_) {
        stop();
    }
    
    // If thread is joinable, wait for it to finish
    if (thread_.joinable()) {
        thread_.join();
    }
}

// Start the worker thread
void WorkerThread::start() {
    // Check if already running
    if (is_running_) {
        return; // Already started
    }
    
    // Reset stop flag
    stop_requested_ = false;
    
    // Create the actual thread
    thread_ = std::thread(&WorkerThread::worker_loop, this);
    
    // Update status
    is_running_ = true;
    set_status(Status::IDLE);
    
    // Note: We don't join here - the thread runs independently
    // until stop() is called
}

// Stop the worker thread gracefully
void WorkerThread::stop() {
    // Set stop flag
    stop_requested_ = true;
    
    // Wait for thread to finish current task (if any)
    if (thread_.joinable()) {
        thread_.join();
    }
    
    // Update status
    is_running_ = false;
    set_status(Status::STOPPED);
}

// Stop the worker thread immediately
void WorkerThread::stop_immediate() {
    // Set stop flag
    stop_requested_ = true;
    
    // Don't wait for current task completion
    // The worker will check the flag and stop as soon as possible
    
    // Note: This is less safe than graceful stop
    // but useful for emergency shutdown scenarios
}

// Check if worker is running
bool WorkerThread::is_running() const {
    return is_running_;
}

// Get current status
WorkerThread::Status WorkerThread::get_status() const {
    return status_;
}

// Get worker ID
size_t WorkerThread::get_id() const {
    return id_;
}

// Get tasks processed count
size_t WorkerThread::get_tasks_processed() const {
    return tasks_processed_;
}

// Get exceptions caught count
size_t WorkerThread::get_exceptions_caught() const {
    return exceptions_caught_;
}

// Main worker loop - runs in separate thread
void WorkerThread::worker_loop() {
    // This method runs in the worker thread, not the main thread
    
    while (!stop_requested_) {
        try {
            // Try to get a task with timeout
            // This allows us to check stop_requested_ periodically
            auto task = task_queue_.pop_task_with_timeout(std::chrono::milliseconds(100));
            
            if (task.has_value()) {
                // We got a task!
                set_status(Status::BUSY);
                
                // Execute the task safely
                execute_task(task.value());
                
                // Task completed successfully
                tasks_processed_++;
                set_status(Status::IDLE);
            }
            // If no task available, loop continues and checks stop_requested_
            
        } catch (const std::exception& e) {
            // This shouldn't happen in normal operation
            // but we handle it just in case
            exceptions_caught_++;
            set_status(Status::IDLE);
            
            // Log the error (in production, you might want proper logging)
            std::cerr << "Worker " << id_ << " caught unexpected exception: " 
                      << e.what() << std::endl;
        }
    }
    
    // Worker is stopping
    set_status(Status::STOPPED);
}

// Execute a single task with exception handling
void WorkerThread::execute_task(Task& task) {
    try {
        // Execute the task
        // This is where the actual work happens!
        task.task_function();
        
        // Task executed successfully
        // Mark task as completed to unblock dependent tasks
        task_queue_.mark_task_completed(task.task_id);
        
        // No exception handling needed here since we're already in a try-catch
        
    } catch (const std::exception& e) {
        // Task threw an exception
        exceptions_caught_++;
        
        // Log the error (in production, you might want proper logging)
        std::cerr << "Worker " << id_ << " caught task exception: " 
                  << e.what() << std::endl;
        
        // Note: We don't re-throw the exception
        // The worker thread continues running and processes more tasks
        // This is important for robustness - one bad task shouldn't kill the worker
        
    } catch (...) {
        // Catch any other type of exception
        exceptions_caught_++;
        
        std::cerr << "Worker " << id_ << " caught unknown exception" << std::endl;
        
        // Again, we don't re-throw - worker continues
    }
}

// Update worker status
void WorkerThread::set_status(Status new_status) {
    status_ = new_status;
}

} // namespace threadpool
