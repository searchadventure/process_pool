#include "process_pool/process_pool.hpp"
#include "process_pool/logger.hpp"
#include "process_pool/error.hpp"
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <csignal>
#include <sys/wait.h>
#include <sched.h>
using namespace std;
namespace process_pool {
bool ProcessPool::create_epoll(){
    epoll_fd_ = epoll_create1(EPOLL_CLOEXEC);
    if(epoll_fd_ < 0){
        PP_ERROR("epoll_create1 failed: %s", strerror(errno));
        return false;
    }
    return true;
}
bool ProcessPool::create_eventfd(){
    event_fd_ = ipc::create_eventfd(0);
    if(event_fd_ < 0) return false;
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.events = EPOLLIN | EPOLLET;
    ev.data.fd = event_fd_;
    if(epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, event_fd_, &ev) < 0){
        PP_ERROR("epoll_ctl eventfd failed: %s", strerror(errno));
        return false;
    }
    return true;
}
bool ProcessPool::create_signalfd(){
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGQUIT);
    sigaddset(&mask, SIGCHLD);
    if(sigprocmask(SIG_BLOCK, &mask, nullptr) < 0){
        PP_ERROR("sigprocmask failed: %s", strerror(errno));
        return false;
    }
    signal_fd_ = ipc::create_signalfd(&mask);
    if(signal_fd_ < 0) return false;
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.events = EPOLLIN | EPOLLET;
    ev.data.fd = signal_fd_;
    if(epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, signal_fd_, &ev) < 0){
        PP_ERROR("epoll_ctl signalfd failed: %s", strerror(errno));
        return false;
    }
    return true;
}
void ProcessPool::set_cpu_affinity(pid_t pid, int core){
    cpu_set_t cs;
    CPU_ZERO(&cs);
    CPU_SET(core, &cs);
    if(sched_setaffinity(pid, sizeof(cs), &cs) < 0){
        PP_WARN("set affinity pid=%d core=%d failed: %s", pid, core, strerror(errno));
    }
}
bool ProcessPool::spawn_worker(WorkerInfo& wi){
    int sv[2];
    if(ipc::create_channel(sv) < 0){
        PP_ERROR("create_channel failed");
        return false;
    }
    pid_t pid = fork();
    if(pid < 0){
        PP_ERROR("fork failed: %s", strerror(errno));
        ipc::close_channel(sv[0]);
        ipc::close_channel(sv[1]);
        return false;
    }
    if(pid == 0){
        close(sv[0]);
        close(epoll_fd_);
        close(event_fd_);
        close(signal_fd_);
        worker_entry(sv[1], (int)workers_.size());
    }
    close(sv[1]);
    wi.pid = pid;
    wi.sock_fd = sv[0];
    wi.busy.store(false, std::memory_order_release);
    wi.current_task.store(0, std::memory_order_release);
    wi.tasks_completed.store(0, std::memory_order_release);
    clock_gettime(CLOCK_MONOTONIC, &wi.last_active);
    if(cfg_.cpu_affinity){
        int core = cfg_.affinity_base + (int)workers_.size();
        wi.cpu_core = core;
        set_cpu_affinity(pid, core);
    }
    struct epoll_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.events = EPOLLIN | EPOLLET | EPOLLRDHUP;
    ev.data.fd = sv[0];
    if(epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, sv[0], &ev) < 0){
        PP_ERROR("epoll_ctl worker fd failed: %s", strerror(errno));
        ipc::close_channel(sv[0]);
        return false;
    }
    PP_INFO("spawned worker %zu pid=%d fd=%d core=%d", workers_.size(), pid, sv[0], wi.cpu_core);
    return true;
}
void ProcessPool::reap_worker(WorkerInfo& wi){
    if(wi.sock_fd >= 0){
        epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, wi.sock_fd, nullptr);
        ipc::close_channel(wi.sock_fd);
        wi.sock_fd = -1;
    }
    if(wi.pid > 0){
        int status;
        waitpid(wi.pid, &status, WNOHANG);
        wi.pid = 0;
    }
}
void ProcessPool::check_dead_workers(){
    for(auto& ws : workers_){
        auto& wi = *ws.info;
        if(wi.pid <= 0) continue;
        int status;
        pid_t r = waitpid(wi.pid, &status, WNOHANG);
        if(r == wi.pid){
            PP_WARN("worker pid=%d died sig=%d restarting", wi.pid, WTERMSIG(status));
            reap_worker(wi);
            if(running_.load(std::memory_order_acquire)) spawn_worker(wi);
        }
    }
}
bool ProcessPool::send_task_to_worker(WorkerInfo& wi, const Task& task){
    IpcMsg msg;
    memset(&msg, 0, sizeof(msg));
    msg.type = MsgType::MSG_TASK;
    msg.task_id = task.id;
    msg.timeout_ms = task.timeout_ms;
    memcpy(&msg.func_ptr, &task.func, sizeof(task.func));
    if(task.arg && task.arg_size > 0 && task.arg_size <= sizeof(msg.data)){
        msg.data_len = task.arg_size;
        memcpy(msg.data, task.arg, task.arg_size);
    }
    ssize_t sent = ipc::send_msg(wi.sock_fd, msg);
    if(sent != sizeof(msg)){
        PP_ERROR("send task to worker pid=%d failed: %s", wi.pid, strerror(errno));
        reap_worker(wi);
        if(running_.load(std::memory_order_acquire)) spawn_worker(wi);
        return false;
    }
    wi.busy.store(true, std::memory_order_release);
    wi.current_task.store(task.id, std::memory_order_release);
    return true;
}
bool ProcessPool::recv_result(int fd, TaskResult& result, int& worker_idx){
    IpcMsg msg;
    ssize_t n = ipc::recv_msg(fd, msg);
    if(n <= 0) return false;
    if(msg.type != MsgType::MSG_RESULT) return false;
    result.id = msg.task_id;
    result.ret = msg.result_code;
    result.err = msg.error_code;
    for(size_t i = 0; i < workers_.size(); ++i){
        if(workers_[i].info->sock_fd == fd){
            worker_idx = (int)i;
            break;
        }
    }
    return true;
}
int ProcessPool::find_idle_worker(){
    int best = -1;
    uint64_t min_tasks = UINT64_MAX;
    for(size_t i = 0; i < workers_.size(); ++i){
        auto& wi = *workers_[i].info;
        if(!wi.busy.load(std::memory_order_acquire) && wi.pid > 0){
            uint64_t tc = wi.tasks_completed.load(std::memory_order_acquire);
            if(tc < min_tasks){ min_tasks = tc; best = (int)i; }
        }
    }
    return best;
}
void ProcessPool::dispatch_loop(){
    PP_INFO("dispatch loop started");
    while(running_.load(std::memory_order_acquire)){
        Task task;
        if(!task_ring_.try_pop(task)){
            usleep((unsigned int)cfg_.epoll_timeout_ms * 1000);
            continue;
        }
        int widx = find_idle_worker();
        if(widx < 0){
            task_ring_.try_push(task);
            usleep(1000);
            continue;
        }
        auto& wi = *workers_[widx].info;
        if(send_task_to_worker(wi, task)){
            submitted_count_.fetch_add(1, std::memory_order_relaxed);
        }
    }
    PP_INFO("dispatch loop ended");
}
void ProcessPool::master_loop(){
    PP_INFO("master loop started %zu workers epoll_fd=%d", workers_.size(), epoll_fd_);
    const int MAXEV = (int)workers_.size() + 8;
    struct epoll_event evs[MAXEV];
    while(running_.load(std::memory_order_acquire)){
        int n = epoll_wait(epoll_fd_, evs, MAXEV, cfg_.epoll_timeout_ms);
        if(n < 0){
            if(errno == EINTR) continue;
            PP_ERROR("epoll_wait failed: %s", strerror(errno));
            break;
        }
        for(int i = 0; i < n; ++i){
            int fd = evs[i].data.fd;
            if(fd == signal_fd_){
                struct signalfd_siginfo info;
                if(read(signal_fd_, &info, sizeof(info)) == sizeof(info)){
                    if(info.ssi_signo == SIGTERM || info.ssi_signo == SIGINT || info.ssi_signo == SIGQUIT){
                        PP_INFO("signal %d shutting down", info.ssi_signo);
                        running_.store(false, std::memory_order_release);
                    }
                }
                continue;
            }
            if(fd == event_fd_){
                uint64_t dummy;
                (void)read(event_fd_, &dummy, sizeof(dummy));
                continue;
            }
            if(evs[i].events & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)){
                for(auto& ws : workers_){
                    if(ws.info->sock_fd == fd){
                        PP_WARN("worker pid=%d disconnected", ws.info->pid);
                        reap_worker(*ws.info);
                        if(running_.load(std::memory_order_acquire)) spawn_worker(*ws.info);
                        break;
                    }
                }
                continue;
            }
            if(evs[i].events & EPOLLIN){
                TaskResult result;
                int widx = -1;
                if(recv_result(fd, result, widx)){
                    auto& wi = *workers_[widx].info;
                    wi.busy.store(false, std::memory_order_release);
                    wi.current_task.store(0, std::memory_order_release);
                    wi.tasks_completed.fetch_add(1, std::memory_order_relaxed);
                    clock_gettime(CLOCK_MONOTONIC, &wi.last_active);
                    completed_count_.fetch_add(1, std::memory_order_relaxed);
                    results_[result.id] = result;
                    auto it = callbacks_.find(result.id);
                    if(it != callbacks_.end() && it->second.cb){
                        it->second.cb(result, it->second.arg);
                        callbacks_.erase(it);
                    }
                }
            }
        }
        check_dead_workers();
    }
    PP_INFO("master loop ended");
}
}
