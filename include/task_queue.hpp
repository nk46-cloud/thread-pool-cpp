#ifndef TASK_QUEUE_HPP
#define TASK_QUEUE_HPP

#include <functional>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <optional>
#include <chrono>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace threadpool {

enum class TaskPriority { 
    LOW = 0, 
    NORMAL = 1, 
    HIGH = 2, 
    CRITICAL = 3 
};

struct TaskDependency {
    size_t task_id;
    std::string description;
    
    TaskDependency(size_t id, const std::string& desc = "") 
        : task_id(id), description(desc) {}
};

struct Task {
    std::function<void()> task_function;
    size_t task_id;
    TaskPriority priority;
    std::chrono::steady_clock::time_point submission_time;
    std::vector<TaskDependency> dependencies;
    bool is_completed;
    bool is_blocked;
    
    Task() 
        : task_id(0)
        , priority(TaskPriority::NORMAL)
        , submission_time(std::chrono::steady_clock::now())
        , is_completed(false)
        , is_blocked(false) {}
    
    Task(std::function<void()> func, 
         TaskPriority prio = TaskPriority::NORMAL,
         size_t id = 0)
        : task_function(std::move(func))
        , task_id(id)
        , priority(prio)
        , submission_time(std::chrono::steady_clock::now())
        , is_completed(false)
        , is_blocked(false) {}
};

class TaskQueue {
public:
    using TaskFunction = std::function<void()>;
    
    explicit TaskQueue(size_t max_size = 0);
    ~TaskQueue() = default;
    
    TaskQueue(const TaskQueue&) = delete;
    TaskQueue& operator=(const TaskQueue&) = delete;
    TaskQueue(TaskQueue&&) = delete;
    TaskQueue& operator=(TaskQueue&&) = delete;
    
    bool push_task(TaskFunction task);
    bool push_task(TaskFunction task, TaskPriority priority);
    bool push_task_with_dependencies(TaskFunction task, 
                                    const std::vector<size_t>& dependencies,
                                    TaskPriority priority = TaskPriority::NORMAL);
    
    std::optional<Task> try_pop_task();
    Task pop_task();
    std::optional<Task> pop_task_with_timeout(std::chrono::milliseconds timeout);
    
    void mark_task_completed(size_t task_id);
    bool empty() const;
    size_t size() const;
    bool full() const;
    void clear();
    void notify_all();
    
    struct QueueStats {
        size_t total_tasks;
        size_t ready_tasks;
        size_t blocked_tasks;
        size_t completed_tasks;
        std::unordered_map<TaskPriority, size_t> tasks_by_priority;
    };
    
    QueueStats get_stats() const;
    bool has_cycles() const;

private:
    mutable std::mutex mutex_;
    std::condition_variable not_empty_cv_;
    std::condition_variable not_full_cv_;
    size_t max_size_;
    size_t next_task_id_;
    
    struct TaskComparator {
        bool operator()(const Task& a, const Task& b) const {
            if (a.priority != b.priority) {
                return static_cast<int>(a.priority) < static_cast<int>(b.priority);
            }
            return a.submission_time > b.submission_time;
        }
    };
    
    std::priority_queue<Task, std::vector<Task>, TaskComparator> ready_queue_;
    std::unordered_map<size_t, Task> all_tasks_;
    std::unordered_map<size_t, std::vector<size_t>> dependency_graph_;
    
    bool is_full_() const;
    bool is_empty_() const;
    bool is_task_ready_(const Task& task) const;
    void update_dependent_tasks_(size_t completed_task_id);
    bool has_cycle_dfs_(size_t task_id, std::unordered_set<size_t>& visited, 
                       std::unordered_set<size_t>& rec_stack) const;
};

} // namespace threadpool

#endif // TASK_QUEUE_HPP

