#include "task_queue.hpp"
#include <algorithm>
#include <iostream>

namespace threadpool {

// Constructor
TaskQueue::TaskQueue(size_t max_size) 
    : max_size_(max_size)
    , next_task_id_(1) {
    // No initialization needed - all members are default-constructed
}

// Push a task to the queue (backward compatibility)
bool TaskQueue::push_task(TaskFunction task) {
    return push_task(std::move(task), TaskPriority::NORMAL);
}

// Push a task with priority to the queue
bool TaskQueue::push_task(TaskFunction task, TaskPriority priority) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    // Wait if queue is full (if size limit is set)
    if (max_size_ > 0) {
        not_full_cv_.wait(lock, [this] { return !is_full_(); });
    }
    
    // Create task with ID
    Task new_task(std::move(task), priority, next_task_id_++);
    
    // Add to all tasks map
    all_tasks_[new_task.task_id] = new_task;
    
    // Check if task is ready to execute
    if (is_task_ready_(new_task)) {
        ready_queue_.push(new_task);
        not_empty_cv_.notify_one();
    }
    
    return true;
}

// Push a task with dependencies to the queue
bool TaskQueue::push_task_with_dependencies(TaskFunction task, 
                                           const std::vector<size_t>& dependencies,
                                           TaskPriority priority) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    // Wait if queue is full (if size limit is set)
    if (max_size_ > 0) {
        not_full_cv_.wait(lock, [this] { return !is_full_(); });
    }
    
    // Create task with ID
    Task new_task(std::move(task), priority, next_task_id_++);
    
    // Add dependencies
    for (size_t dep_id : dependencies) {
        new_task.dependencies.emplace_back(dep_id);
    }
    
    // Add to all tasks map
    all_tasks_[new_task.task_id] = new_task;
    
    // Build dependency graph
    for (size_t dep_id : dependencies) {
        dependency_graph_[dep_id].push_back(new_task.task_id);
    }
    
    // Check for cycles
    if (has_cycles()) {
        std::cerr << "Warning: Cycle detected in dependency graph for task " 
                  << new_task.task_id << std::endl;
        return false;
    }
    
    // Check if task is ready to execute
    if (is_task_ready_(new_task)) {
        ready_queue_.push(new_task);
        not_empty_cv_.notify_one();
    }
    
    return true;
}

// Try to pop a task (non-blocking)
std::optional<Task> TaskQueue::try_pop_task() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (is_empty_()) {
        return std::nullopt;  // No task available
    }
    
    // Get task from front of queue
    Task task = ready_queue_.top();
    ready_queue_.pop();
    
    // Notify waiting producers that space is available
    if (max_size_ > 0) {
        not_full_cv_.notify_one();
    }
    
    return task;
}

// Pop a task (blocking)
Task TaskQueue::pop_task() {
    std::unique_lock<std::mutex> lock(mutex_);
    
    // Wait until a task becomes available
    not_empty_cv_.wait(lock, [this] { return !is_empty_(); });
    
    // Get task from front of queue
    Task task = ready_queue_.top();
    ready_queue_.pop();
    
    // Notify waiting producers that space is available
    if (max_size_ > 0) {
        not_full_cv_.notify_one();
    }
    
    return task;
}

// Pop a task with timeout
std::optional<Task> TaskQueue::pop_task_with_timeout(std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    // Wait until a task becomes available or timeout occurs
    bool task_available = not_empty_cv_.wait_for(lock, timeout, [this] { return !is_empty_(); });
    
    if (!task_available) {
        return std::nullopt;  // Timeout occurred
    }
    
    // Get task from front of queue
    Task task = ready_queue_.top();
    ready_queue_.pop();
    
    // Notify waiting producers that space is available
    if (max_size_ > 0) {
        not_full_cv_.notify_one();
    }
    
    return task;
}

// Mark a task as completed
void TaskQueue::mark_task_completed(size_t task_id) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    auto it = all_tasks_.find(task_id);
    if (it == all_tasks_.end()) {
        return; // Task not found
    }
    
    it->second.is_completed = true;
    
    // Update dependent tasks
    update_dependent_tasks_(task_id);
}

// Check if queue is empty
bool TaskQueue::empty() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return is_empty_();
}

// Get current queue size
size_t TaskQueue::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return ready_queue_.size();
}

// Check if queue is full
bool TaskQueue::full() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return is_full_();
}

// Clear all tasks
void TaskQueue::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // Clear the priority queue
    while (!ready_queue_.empty()) {
        ready_queue_.pop();
    }
    
    // Clear all tasks and dependency graph
    all_tasks_.clear();
    dependency_graph_.clear();
    
    // Notify waiting producers that space is available
    if (max_size_ > 0) {
        not_full_cv_.notify_all();
    }
}

// Notify all waiting threads
void TaskQueue::notify_all() {
    // We need to lock to ensure thread safety
    std::lock_guard<std::mutex> lock(mutex_);
    
    // Wake up all waiting consumers and producers
    not_empty_cv_.notify_all();
    not_full_cv_.notify_all();
}

// Get queue statistics
TaskQueue::QueueStats TaskQueue::get_stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    QueueStats stats;
    stats.total_tasks = all_tasks_.size();
    stats.ready_tasks = ready_queue_.size();
    stats.completed_tasks = 0;
    stats.blocked_tasks = 0;
    
    // Count tasks by status and priority
    for (const auto& [id, task] : all_tasks_) {
        if (task.is_completed) {
            stats.completed_tasks++;
        } else if (!task.is_blocked && is_task_ready_(task)) {
            stats.ready_tasks++;
        } else {
            stats.blocked_tasks++;
        }
        
        stats.tasks_by_priority[task.priority]++;
    }
    
    return stats;
}

// Check for cycles in dependency graph
bool TaskQueue::has_cycles() const {
    std::unordered_set<size_t> visited;
    std::unordered_set<size_t> rec_stack;
    
    for (const auto& [task_id, task] : all_tasks_) {
        if (visited.find(task_id) == visited.end()) {
            if (has_cycle_dfs_(task_id, visited, rec_stack)) {
                return true;
            }
        }
    }
    
    return false;
}

// Private helper methods

bool TaskQueue::is_full_() const {
    return max_size_ > 0 && all_tasks_.size() >= max_size_;
}

bool TaskQueue::is_empty_() const {
    return ready_queue_.empty();
}

bool TaskQueue::is_task_ready_(const Task& task) const {
    // Check if all dependencies are completed
    for (const auto& dep : task.dependencies) {
        auto it = all_tasks_.find(dep.task_id);
        if (it == all_tasks_.end() || !it->second.is_completed) {
            return false; // Dependency not completed
        }
    }
    return true; // All dependencies completed
}

void TaskQueue::update_dependent_tasks_(size_t completed_task_id) {
    auto dep_it = dependency_graph_.find(completed_task_id);
    if (dep_it == dependency_graph_.end()) {
        return; // No dependent tasks
    }
    
    // Check each dependent task
    for (size_t dependent_task_id : dep_it->second) {
        auto task_it = all_tasks_.find(dependent_task_id);
        if (task_it == all_tasks_.end()) {
            continue; // Task not found
        }
        
        Task& dependent_task = task_it->second;
        if (dependent_task.is_completed || dependent_task.is_blocked) {
            continue; // Already completed or blocked
        }
        
        // Check if all dependencies are now completed
        if (is_task_ready_(dependent_task)) {
            dependent_task.is_blocked = false;
            ready_queue_.push(dependent_task);
            not_empty_cv_.notify_one();
        }
    }
}

bool TaskQueue::has_cycle_dfs_(size_t task_id, std::unordered_set<size_t>& visited,
                              std::unordered_set<size_t>& rec_stack) const {
    visited.insert(task_id);
    rec_stack.insert(task_id);
    
    auto it = all_tasks_.find(task_id);
    if (it != all_tasks_.end()) {
        for (const auto& dep : it->second.dependencies) {
            if (visited.find(dep.task_id) == visited.end()) {
                if (has_cycle_dfs_(dep.task_id, visited, rec_stack)) {
                    return true;
                }
            } else if (rec_stack.find(dep.task_id) != rec_stack.end()) {
                return true; // Back edge found - cycle detected
            }
        }
    }
    
    rec_stack.erase(task_id);
    return false;
}

} // namespace threadpool
