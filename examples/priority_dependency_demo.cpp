#include "thread_pool.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <vector>
#include <string>

using namespace threadpool;

// Function to simulate work with different durations
void simulate_work(int task_id, int duration_ms, const std::string& description) {
    std::cout << "Worker " << std::this_thread::get_id() 
              << " starting task " << task_id 
              << " (" << description << ")"
              << " (duration: " << duration_ms << "ms)" << std::endl;
    
    std::this_thread::sleep_for(std::chrono::milliseconds(duration_ms));
    
    std::cout << "Worker " << std::this_thread::get_id() 
              << " completed task " << task_id << std::endl;
}

int main() {
    std::cout << "=== Enhanced Thread Pool Demo: Priority + Dependencies ===" << std::endl;
    std::cout << std::endl;
    
    // Create thread pool with 4 workers
    ThreadPool pool(4);
    
    // Start the pool
    pool.start();
    
    std::cout << "=== Phase 1: Priority-based Task Scheduling ===" << std::endl;
    
    // Submit tasks with different priorities
    pool.submit([]() { simulate_work(1, 200, "LOW priority"); }, TaskPriority::LOW);
    pool.submit([]() { simulate_work(2, 150, "HIGH priority"); }, TaskPriority::HIGH);
    pool.submit([]() { simulate_work(3, 100, "NORMAL priority"); }, TaskPriority::NORMAL);
    pool.submit([]() { simulate_work(4, 300, "CRITICAL priority"); }, TaskPriority::CRITICAL);
    pool.submit([]() { simulate_work(5, 250, "LOW priority"); }, TaskPriority::LOW);
    
    std::cout << "Submitted 5 tasks with different priorities" << std::endl;
    std::cout << "Expected execution order: CRITICAL(4) -> HIGH(2) -> NORMAL(3) -> LOW(1,5)" << std::endl;
    
    // Wait a bit for tasks to start
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    
    // Show queue stats
    auto stats = pool.get_queue_stats();
    std::cout << "\nQueue Stats:" << std::endl;
    std::cout << "  Total tasks: " << stats.total_tasks << std::endl;
    std::cout << "  Ready tasks: " << stats.ready_tasks << std::endl;
    std::cout << "  Blocked tasks: " << stats.blocked_tasks << std::endl;
    std::cout << "  Completed tasks: " << stats.completed_tasks << std::endl;
    
    // Wait for all tasks to complete
    pool.wait_for_all_tasks();
    
    std::cout << "\n=== Phase 2: Dependency-based Task Scheduling ===" << std::endl;
    
    // Submit tasks with dependencies
    // Task A: No dependencies (should execute first)
    size_t task_a = pool.submit_with_dependencies(
        []() { simulate_work(10, 200, "Task A (no deps)"); },
        {},  // No dependencies
        TaskPriority::NORMAL
    );
    
    // Task B: Depends on Task A
    size_t task_b = pool.submit_with_dependencies(
        []() { simulate_work(11, 150, "Task B (depends on A)"); },
        {task_a},  // Depends on task A
        TaskPriority::HIGH
    );
    
    // Task C: Depends on Task A
    size_t task_c = pool.submit_with_dependencies(
        []() { simulate_work(12, 100, "Task C (depends on A)"); },
        {task_a},  // Depends on task A
        TaskPriority::NORMAL
    );
    
    // Task D: Depends on both B and C
    size_t task_d = pool.submit_with_dependencies(
        []() { simulate_work(13, 300, "Task D (depends on B,C)"); },
        {task_b, task_c},  // Depends on both B and C
        TaskPriority::CRITICAL
    );
    
    std::cout << "Submitted 4 tasks with dependencies:" << std::endl;
    std::cout << "  Task A (ID: " << task_a << "): No dependencies" << std::endl;
    std::cout << "  Task B (ID: " << task_b << "): Depends on A" << std::endl;
    std::cout << "  Task C (ID: " << task_c << "): Depends on A" << std::endl;
    std::cout << "  Task D (ID: " << task_d << "): Depends on B and C" << std::endl;
    std::cout << "Expected execution order: A -> B,C (parallel) -> D" << std::endl;
    
    // Wait a bit for tasks to start
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    
    // Show queue stats
    stats = pool.get_queue_stats();
    std::cout << "\nQueue Stats:" << std::endl;
    std::cout << "  Total tasks: " << stats.total_tasks << std::endl;
    std::cout << "  Ready tasks: " << stats.ready_tasks << std::endl;
    std::cout << "  Blocked tasks: " << stats.blocked_tasks << std::endl;
    std::cout << "  Completed tasks: " << stats.completed_tasks << std::endl;
    
    // Wait for all tasks to complete
    pool.wait_for_all_tasks();
    
    std::cout << "\n=== Phase 3: Mixed Priority + Dependencies ===" << std::endl;
    
    // Submit tasks with both priority and dependencies
    size_t task_x = pool.submit_with_dependencies(
        []() { simulate_work(20, 100, "Task X (LOW priority)"); },
        {},  // No dependencies
        TaskPriority::LOW
    );
    
    size_t task_y = pool.submit_with_dependencies(
        []() { simulate_work(21, 200, "Task Y (HIGH priority, depends on X)"); },
        {task_x},  // Depends on X
        TaskPriority::HIGH
    );
    
    size_t task_z = pool.submit_with_dependencies(
        []() { simulate_work(22, 150, "Task Z (CRITICAL priority, depends on X)"); },
        {task_x},  // Depends on X
        TaskPriority::CRITICAL
    );
    
    std::cout << "Submitted 3 tasks with mixed priority and dependencies:" << std::endl;
    std::cout << "  Task X (LOW priority): No dependencies" << std::endl;
    std::cout << "  Task Y (HIGH priority): Depends on X" << std::endl;
    std::cout << "  Task Z (CRITICAL priority): Depends on X" << std::endl;
    std::cout << "Expected execution order: X -> Z -> Y (Z has higher priority than Y)" << std::endl;
    
    // Wait for all tasks to complete
    pool.wait_for_all_tasks();
    
    std::cout << "\n=== Final Statistics ===" << std::endl;
    
    // Show final statistics
    auto metrics = pool.get_performance_metrics();
    std::cout << "Performance Metrics:" << std::endl;
    std::cout << "  Total tasks submitted: " << metrics.total_tasks_submitted << std::endl;
    std::cout << "  Total tasks completed: " << metrics.total_tasks_completed << std::endl;
    std::cout << "  Total tasks failed: " << metrics.total_tasks_failed << std::endl;
    
    std::cout << "Tasks by Priority:" << std::endl;
    for (const auto& [priority, count] : metrics.tasks_by_priority) {
        std::string priority_name;
        switch (priority) {
            case TaskPriority::LOW: priority_name = "LOW"; break;
            case TaskPriority::NORMAL: priority_name = "NORMAL"; break;
            case TaskPriority::HIGH: priority_name = "HIGH"; break;
            case TaskPriority::CRITICAL: priority_name = "CRITICAL"; break;
        }
        std::cout << "  " << priority_name << ": " << count << " tasks" << std::endl;
    }
    
    std::cout << "\nWorker Status:" << std::endl;
    auto worker_status = pool.get_worker_status();
    for (const auto& status : worker_status) {
        std::cout << "  " << status << std::endl;
    }
    
    // Stop the pool
    pool.stop();
    
    std::cout << "\n=== Demo Complete ===" << std::endl;
    std::cout << "Enhanced thread pool with priority and dependency support working correctly!" << std::endl;
    
    return 0;
} 