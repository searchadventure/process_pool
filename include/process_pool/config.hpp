#pragma once
#include <string>
#include <cstddef>
#include <cstdint>
namespace process_pool {
using std::string;
using std::size_t;
struct Config{
    size_t num_workers = 4;
    size_t max_tasks_per_worker = 0;
    size_t task_queue_size = 4096;
    int task_timeout_ms = 5000;
    int worker_idle_timeout_ms = 60000;
    int epoll_timeout_ms = 50;
    int poll_timeout_ms = 50;
    bool daemonize = false;
    string pid_file;
    string log_file;
    int log_level = 2;
    bool log_to_stdout = true;
    string worker_name = "pp_worker";
    bool cpu_affinity = false;
    int affinity_base = 0;
    bool use_shm = true;
    size_t shm_pool_size = 16777216;
    int shm_key_base = 0x7000;
    size_t ring_buffer_size = 4096;
    int max_restart_interval_ms = 1000;
    int graceful_timeout_ms = 10000;
    Config() = default;
    Config& set_workers(size_t n){
        num_workers = n;
        return *this;
    }
    Config& set_task_timeout(int ms){
        task_timeout_ms = ms;
        return *this;
    }
    Config& set_queue_size(size_t n){
        task_queue_size = n;
        return *this;
    }
    Config& set_daemon(bool d){
        daemonize = d;
        return *this;
    }
    Config& set_pid_file(const string& f){
        pid_file = f;
        return *this;
    }
    Config& set_log_file(const string& f){
        log_file = f;
        return *this;
    }
    Config& set_log_level(int l){
        log_level = l;
        return *this;
    }
    Config& set_cpu_affinity(bool a, int base = 0){
        cpu_affinity = a;
        affinity_base = base;
        return *this;
    }
    Config& set_shm(bool s, size_t sz = 16777216){
        use_shm = s;
        shm_pool_size = sz;
        return *this;
    }
    Config& set_ring_size(size_t n){
        ring_buffer_size = n;
        return *this;
    }
};
}
