#pragma once
#include "process_pool/task.hpp"
#include "process_pool/config.hpp"
#include "process_pool/error.hpp"
#include "process_pool/logger.hpp"
#include "process_pool/ring_buffer.hpp"
#include "process_pool/shm_pool.hpp"
#include <vector>
#include <unordered_map>
#include <atomic>
#include <thread>
#include <memory>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/signalfd.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
namespace process_pool {
using std::vector;
using std::unordered_map;
using std::atomic;
using std::thread;
using std::string;
using std::size_t;
using std::uint32_t;
using std::uint64_t;
using std::unique_ptr;
enum class MsgType : uint32_t{
    MSG_TASK = 1,
    MSG_RESULT = 2,
    MSG_QUIT = 3,
    MSG_ACK = 4,
    MSG_BATCH = 5,
};
struct IpcMsg{
    MsgType type;
    TaskId task_id;
    int timeout_ms;
    int result_code;
    int error_code;
    uint32_t data_len;
    uint64_t func_ptr;
    uint32_t batch_count;
    uint32_t shm_offset_lo;
    uint32_t shm_offset_hi;
    uint32_t shm_size;
    char data[4048];
};
struct WorkerInfo{
    pid_t pid;
    int sock_fd;
    int cpu_core;
    atomic<bool> busy;
    atomic<TaskId> current_task;
    atomic<uint64_t> tasks_completed;
    struct timespec last_active;
    WorkerInfo() : pid(0), sock_fd(-1), cpu_core(-1), busy(false), current_task(0), tasks_completed(0){
        last_active.tv_sec = 0;
        last_active.tv_nsec = 0;
    }
};
struct alignas(64) WorkerSlot{
    unique_ptr<WorkerInfo> info;
};
bool daemonize(const string& pid_file = "");
void worker_entry(int sock_fd, int worker_id);
namespace ipc{
int create_channel(int sv[2]);
void close_channel(int fd);
bool set_nonblocking(int fd);
int create_eventfd(unsigned int initval = 0);
int create_signalfd(const sigset_t* mask);
ssize_t send_msg(int fd, const IpcMsg& msg);
ssize_t recv_msg(int fd, IpcMsg& msg);
int poll_read(int fd, int timeout_ms);
}
class ProcessPool{
public:
    ProcessPool();
    explicit ProcessPool(const Config& cfg);
    ~ProcessPool();
    ProcessPool(const ProcessPool&) = delete;
    ProcessPool& operator=(const ProcessPool&) = delete;
    bool init();
    bool init(const Config& cfg);
    bool start();
    void stop();
    void shutdown(){ stop(); }
    TaskId submit(TaskFunc func, void* arg = nullptr, uint32_t arg_size = 0, int timeout_ms = -1, TaskCallback cb = nullptr, void* cb_arg = nullptr);
    TaskId submit(const Task& task, TaskCallback cb = nullptr, void* cb_arg = nullptr);
    bool wait(TaskId id, int timeout_ms = -1);
    bool wait_all(int timeout_ms = -1);
    TaskResult result(TaskId id);
    vector<TaskResult> results();
    size_t pending() const;
    size_t active() const;
    size_t worker_count() const{ return workers_.size(); }
    bool running() const{ return running_.load(std::memory_order_acquire); }
    Config& config(){ return cfg_; }
private:
    struct CbEntry{ TaskCallback cb; void* arg; };
    void init_signal_handlers();
    static void signal_handler(int sig);
    bool create_epoll();
    bool create_eventfd();
    bool create_signalfd();
    bool spawn_worker(WorkerInfo& wi);
    void reap_worker(WorkerInfo& wi);
    void master_loop();
    void dispatch_loop();
    bool send_task_to_worker(WorkerInfo& wi, const Task& task);
    bool recv_result(int fd, TaskResult& result, int& worker_idx);
    int find_idle_worker();
    void check_dead_workers();
    void set_cpu_affinity(pid_t pid, int core);
    Config cfg_;
    vector<WorkerSlot> workers_;
    RingBuffer<Task, 4096> task_ring_;
    unordered_map<TaskId, TaskResult> results_;
    unordered_map<TaskId, CbEntry> callbacks_;
    atomic<bool> running_;
    atomic<TaskId> next_task_id_;
    thread master_thread_;
    thread dispatch_thread_;
    int epoll_fd_;
    int event_fd_;
    int signal_fd_;
    int self_pipe_[2];
    ShmPool shm_pool_;
    atomic<uint64_t> submitted_count_;
    atomic<uint64_t> completed_count_;
    atomic<uint64_t> failed_count_;
    static ProcessPool* s_instance_;
    static volatile sig_atomic_t s_signal_received;
};
}
