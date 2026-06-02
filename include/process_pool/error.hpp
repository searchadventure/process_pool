#pragma once
#include <exception>
#include <string>
#include <cstring>
namespace process_pool {
using std::string;
using std::to_string;
using std::exception;
enum class ErrorCode : int {
    OK = 0,
    ERR_SYSTEM = -1,
    ERR_FORK_FAILED = -2,
    ERR_PIPE_FAILED = -3,
    ERR_SOCKET_FAILED = -4,
    ERR_WORKER_DIED = -5,
    ERR_TASK_REJECTED = -6,
    ERR_TIMEOUT = -7,
    ERR_INVALID_ARG = -8,
    ERR_NOT_INITIALIZED = -9,
    ERR_ALREADY_RUNNING = -10,
    ERR_NO_WORKERS = -11,
    ERR_DAEMON_FAILED = -12,
    ERR_SIGNAL_FAILED = -13,
    ERR_WOULD_BLOCK = -14,
    ERR_BAD_MSG = -15,
    ERR_SHUTDOWN = -16,
    ERR_EPOLL_FAILED = -17,
    ERR_EVENTFD_FAILED = -18,
    ERR_SIGNALFD_FAILED = -19,
    ERR_SHM_FAILED = -20,
    ERR_MMAP_FAILED = -21,
    ERR_AFFINITY_FAILED = -22,
    ERR_NUMA_FAILED = -23,
    ERR_RING_FULL = -24,
    ERR_RING_EMPTY = -25,
    ERR_OOM = -26,
    ERR_QUEUE_FULL = -27,
};
class Error : public exception {
public:
Error(ErrorCode c, const string& s = "") : c_(c), m_(s){
    fm_ = "[" + to_string((int)c) + "] " + m_;
}
const char* what() const noexcept override{
    return fm_.c_str();
}
ErrorCode code() const noexcept{
    return c_;
}
static Error from_errno(const string& pfx = ""){
    return Error(ErrorCode::ERR_SYSTEM, pfx + strerror(errno));
}
private:
    ErrorCode c_;
    string m_, fm_;
};
inline const char* error_str(ErrorCode c){
    switch(c){
    case ErrorCode::OK: return "OK";
    case ErrorCode::ERR_SYSTEM: return "system error";
    case ErrorCode::ERR_FORK_FAILED: return "fork failed";
    case ErrorCode::ERR_PIPE_FAILED: return "pipe failed";
    case ErrorCode::ERR_SOCKET_FAILED: return "socket failed";
    case ErrorCode::ERR_WORKER_DIED: return "worker died";
    case ErrorCode::ERR_TASK_REJECTED: return "task rejected";
    case ErrorCode::ERR_TIMEOUT: return "timeout";
    case ErrorCode::ERR_INVALID_ARG: return "invalid arg";
    case ErrorCode::ERR_NOT_INITIALIZED: return "not init";
    case ErrorCode::ERR_ALREADY_RUNNING: return "already running";
    case ErrorCode::ERR_NO_WORKERS: return "no workers";
    case ErrorCode::ERR_DAEMON_FAILED: return "daemon failed";
    case ErrorCode::ERR_SIGNAL_FAILED: return "signal failed";
    case ErrorCode::ERR_WOULD_BLOCK: return "would block";
    case ErrorCode::ERR_BAD_MSG: return "bad msg";
    case ErrorCode::ERR_SHUTDOWN: return "shutting down";
    case ErrorCode::ERR_EPOLL_FAILED: return "epoll failed";
    case ErrorCode::ERR_EVENTFD_FAILED: return "eventfd failed";
    case ErrorCode::ERR_SIGNALFD_FAILED: return "signalfd failed";
    case ErrorCode::ERR_SHM_FAILED: return "shm failed";
    case ErrorCode::ERR_MMAP_FAILED: return "mmap failed";
    case ErrorCode::ERR_AFFINITY_FAILED: return "affinity failed";
    case ErrorCode::ERR_NUMA_FAILED: return "numa failed";
    case ErrorCode::ERR_RING_FULL: return "ring full";
    case ErrorCode::ERR_RING_EMPTY: return "ring empty";
    case ErrorCode::ERR_OOM: return "oom";
    case ErrorCode::ERR_QUEUE_FULL: return "queue full";
    default: return "???";
    }
}
}
