#pragma once
#include <cstdint>
#include <cstring>
namespace process_pool {
using std::uint32_t;
using std::uint64_t;
using std::size_t;
using TaskFunc = int (*)(void*);
using TaskId = uint64_t;
static constexpr uint32_t TASK_ARG_MAX = 4080;
struct Task{
    TaskId id;
    TaskFunc func;
    void* arg;
    uint32_t arg_size;
    int timeout_ms;
    Task() : id(0), func(nullptr), arg(nullptr), arg_size(0), timeout_ms(-1){
    }
    Task(TaskId i, TaskFunc f, void* a, uint32_t sz = 0, int t = -1) : id(i), func(f), arg(a), arg_size(sz), timeout_ms(t){
    }
};
struct TaskResult{
    TaskId id;
    int ret;
    int err;
    TaskResult() : id(0), ret(0), err(0){
    }
    TaskResult(TaskId i, int r, int e = 0) : id(i), ret(r), err(e){
    }
    bool ok() const{
        return ret == 0 && err == 0;
    }
};
using TaskCallback = void (*)(const TaskResult&, void*);
struct TaskBatch{
    Task* tasks;
    uint32_t count;
    TaskBatch() : tasks(nullptr), count(0){
    }
    TaskBatch(Task* t, uint32_t c) : tasks(t), count(c){
    }
};
enum class TaskPriority : uint8_t{
    LOW = 0,
    NORMAL = 1,
    HIGH = 2,
    CRITICAL = 3,
};
}
