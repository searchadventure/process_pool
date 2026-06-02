#include "process_pool/process_pool.hpp"
#include "process_pool/logger.hpp"
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <csignal>
#include <sys/wait.h>
#include <chrono>
using namespace std;
namespace process_pool {
ProcessPool* ProcessPool::s_instance_ = nullptr;
volatile sig_atomic_t ProcessPool::s_signal_received = 0;
void ProcessPool::signal_handler(int sig){
    s_signal_received = sig;
    if(s_instance_) s_instance_->running_.store(false, memory_order_release);
}
void ProcessPool::init_signal_handlers(){
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGQUIT, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_DFL);
}
ProcessPool::ProcessPool()
    : running_(false), next_task_id_(1), epoll_fd_(-1), event_fd_(-1), signal_fd_(-1),
      submitted_count_(0), completed_count_(0), failed_count_(0){
    s_instance_ = this;
    self_pipe_[0] = -1;
    self_pipe_[1] = -1;
}
ProcessPool::ProcessPool(const Config& cfg)
    : cfg_(cfg), running_(false), next_task_id_(1), epoll_fd_(-1), event_fd_(-1), signal_fd_(-1),
      submitted_count_(0), completed_count_(0), failed_count_(0){
    s_instance_ = this;
    self_pipe_[0] = -1;
    self_pipe_[1] = -1;
}
ProcessPool::~ProcessPool(){
    shutdown();
    s_instance_ = nullptr;
}
bool ProcessPool::init(){
    return init(cfg_);
}
bool ProcessPool::init(const Config& cfg){
    cfg_ = cfg;
    Logger::instance().init(cfg_.log_file, cfg_.log_level, cfg_.log_to_stdout);
    init_signal_handlers();
    return true;
}
bool ProcessPool::start(){
    if(running_.load(memory_order_acquire)) return true;
    if(cfg_.daemonize){
        if(!daemonize(cfg_.pid_file)){
            PP_ERROR("daemonize failed");
            return false;
        }
        Logger::instance().init(cfg_.log_file, cfg_.log_level, false);
    }
    if(!create_epoll()) return false;
    if(!create_eventfd()) return false;
    if(!create_signalfd()) return false;
    if(cfg_.use_shm){
        char nm[64];
        snprintf(nm, sizeof(nm), "/pp_shm_%d", getpid());
        if(!shm_pool_.create(nm, cfg_.shm_pool_size)){
            PP_WARN("shm pool create failed, continuing without shm");
        } else {
            PP_INFO("shm pool created: %s size=%zu", nm, cfg_.shm_pool_size);
        }
    }
    running_.store(true, memory_order_release);
    workers_.reserve(cfg_.num_workers);
    for(size_t i = 0; i < cfg_.num_workers; ++i){
        auto wi = make_unique<WorkerInfo>();
        if(!spawn_worker(*wi)){
            PP_ERROR("spawn worker %zu failed", i);
            stop();
            return false;
        }
        WorkerSlot ws;
        ws.info = move(wi);
        workers_.push_back(move(ws));
    }
    if(cfg_.cpu_affinity){
        set_cpu_affinity(getpid(), cfg_.affinity_base + (int)cfg_.num_workers);
    }
    dispatch_thread_ = thread(&ProcessPool::dispatch_loop, this);
    master_thread_ = thread(&ProcessPool::master_loop, this);
    PP_INFO("pool started workers=%zu epoll=%d eventfd=%d signalfd=%d affinity=%d shm=%d",
        workers_.size(), epoll_fd_, event_fd_, signal_fd_, cfg_.cpu_affinity, cfg_.use_shm);
    return true;
}
void ProcessPool::stop(){
    if(!running_.load(memory_order_acquire)) return;
    running_.store(false, memory_order_release);
    uint64_t wake = 1;
    if(event_fd_ >= 0) (void)write(event_fd_, &wake, sizeof(wake));
    for(auto& ws : workers_){
        auto& wi = *ws.info;
        if(wi.sock_fd >= 0){
            IpcMsg msg;
            memset(&msg, 0, sizeof(msg));
            msg.type = MsgType::MSG_QUIT;
            ipc::send_msg(wi.sock_fd, msg);
        }
    }
    if(dispatch_thread_.joinable()) dispatch_thread_.join();
    if(master_thread_.joinable()) master_thread_.join();
    for(auto& ws : workers_) reap_worker(*ws.info);
    workers_.clear();
    if(signal_fd_ >= 0){ close(signal_fd_); signal_fd_ = -1; }
    if(event_fd_ >= 0){ close(event_fd_); event_fd_ = -1; }
    if(epoll_fd_ >= 0){ close(epoll_fd_); epoll_fd_ = -1; }
    shm_pool_.destroy();
    PP_INFO("pool stopped submitted=%lu completed=%lu failed=%lu",
        submitted_count_.load(), completed_count_.load(), failed_count_.load());
}
TaskId ProcessPool::submit(TaskFunc func, void* arg, uint32_t arg_size, int timeout_ms, TaskCallback cb, void* cb_arg){
    Task task(next_task_id_.fetch_add(1, memory_order_relaxed), func, arg, arg_size, timeout_ms);
    return submit(task, cb, cb_arg);
}
TaskId ProcessPool::submit(const Task& task, TaskCallback cb, void* cb_arg){
    if(!running_.load(memory_order_acquire)) return 0;
    Task t = task;
    if(t.id == 0) t.id = next_task_id_.fetch_add(1, memory_order_relaxed);
    if(!task_ring_.try_push(t)){
        failed_count_.fetch_add(1, memory_order_relaxed);
        PP_WARN("ring full task %lu rejected", (unsigned long)t.id);
        return 0;
    }
    return t.id;
}
bool ProcessPool::wait(TaskId id, int timeout_ms){
    if(timeout_ms < 0) timeout_ms = cfg_.task_timeout_ms;
    auto deadline = chrono::steady_clock::now() + chrono::milliseconds(timeout_ms);
    while(chrono::steady_clock::now() < deadline){
        auto it = results_.find(id);
        if(it != results_.end()) return true;
        usleep(100);
    }
    return false;
}
bool ProcessPool::wait_all(int timeout_ms){
    if(timeout_ms < 0) timeout_ms = 30000;
    auto deadline = chrono::steady_clock::now() + chrono::milliseconds(timeout_ms);
    while(chrono::steady_clock::now() < deadline){
        if(task_ring_.empty()){
            bool idle = true;
            for(auto& ws : workers_){
                if(ws.info->busy.load(memory_order_acquire)){ idle = false; break; }
            }
            if(idle) return true;
        }
        usleep(1000);
    }
    return false;
}
TaskResult ProcessPool::result(TaskId id){
    auto it = results_.find(id);
    if(it == results_.end()) return TaskResult();
    return it->second;
}
vector<TaskResult> ProcessPool::results(){
    vector<TaskResult> r;
    r.reserve(results_.size());
    for(const auto& kv : results_) r.push_back(kv.second);
    return r;
}
size_t ProcessPool::pending() const{
    return task_ring_.size();
}
size_t ProcessPool::active() const{
    size_t n = 0;
    for(const auto& ws : workers_){
        if(ws.info->busy.load(memory_order_acquire)) ++n;
    }
    return n;
}
}
