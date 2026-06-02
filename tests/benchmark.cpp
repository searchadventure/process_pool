#include "process_pool/process_pool.hpp"
#include "process_pool/ring_buffer.hpp"
#include "process_pool/shm_pool.hpp"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <cmath>
#include <vector>
#include <algorithm>
#include <unistd.h>
#include <sys/resource.h>
using namespace std;
using namespace process_pool;
using Clock = chrono::high_resolution_clock;
using Ms = chrono::microseconds;
using Sec = chrono::duration<double>;
struct BenchArg {
    int id;
    int data[64];
};
int cpu_task(void* arg) {
    BenchArg* a = (BenchArg*)arg;
    volatile double sum = 0;
    for (int i = 0; i < 1000; ++i) sum += sqrt((double)(a->id * i + 1));
    return (int)sum;
}
int io_task(void* arg) {
    usleep(100);
    return 0;
}
int nop_task(void* arg) {
    return ((BenchArg*)arg)->id;
}
struct LatencySample {
    int task_id;
    double lat_us;
};
void run_throughput_bench(ProcessPool& pool, TaskFunc f, const string& name, int n_tasks, int arg_size) {
    vector<BenchArg> args(n_tasks);
    vector<TaskId> ids(n_tasks);
    for (int i = 0; i < n_tasks; ++i) args[i].id = i;
    auto t0 = Clock::now();
   for (int i = 0; i < n_tasks; ++i) ids[i] = pool.submit(f, &args[i], arg_size);
    auto t1 = Clock::now();
    double submit_us = chrono::duration_cast<Ms>(t1 - t0).count() / (double)n_tasks;
    pool.wait_all(30000);
    auto t2 = Clock::now();
   double total_s = chrono::duration_cast<Sec>(t2 - t0).count();
    double submit_tp = n_tasks / chrono::duration_cast<Sec>(t1 - t0).count();
    double total_tp = n_tasks / total_s;
    cout << left << setw(20) << name
         << right << setw(10) << n_tasks
        << setw(14) << fixed << setprecision(1) << total_tp
         << setw(14) << setprecision(1) << submit_tp
         << setw(14) << setprecision(1) << submit_us
         << setw(14) << setprecision(2) << total_s << endl;
}
void run_latency_bench(ProcessPool& pool, TaskFunc f, const string& name, int n_tasks) {
    vector<BenchArg> args(n_tasks);
    vector<TaskId> ids(n_tasks);
    vector<double> lats(n_tasks);
    for (int i = 0; i < n_tasks; ++i) args[i].id = i;
    for (int i = 0; i < n_tasks; ++i) {
        auto t0 = Clock::now();
        ids[i] = pool.submit(f, &args[i], sizeof(BenchArg));
        pool.wait(ids[i], 10000);
        auto t1 = Clock::now();
        lats[i] = chrono::duration_cast<Ms>(t1 - t0).count();
    }
    sort(lats.begin(), lats.end());
        auto pct = [&](double p) {
        return lats[(size_t)(n_tasks * p)];
    };
    cout << left << setw(20) << name
         << right << setw(10) << n_tasks
         << setw(14) << fixed << setprecision(1) << pct(0.50)
          << setw(14) << setprecision(1) << pct(0.95)
         << setw(14) << setprecision(1) << pct(0.99)
          << setw(14) << setprecision(1) << pct(1.00) << endl;
}
void run_ring_buffer_bench() {
    static constexpr int N = 1000000;
    static constexpr int CAP = 4096;
    RingBuffer<int, CAP> rb;
    int val;
    auto t0 = Clock::now();
    for (int batch = 0; batch < N / CAP; ++batch) {
        for (int i = 0; i < CAP; ++i) while (!rb.try_push(batch * CAP + i));
         for (int i = 0; i < CAP; ++i) while (!rb.try_pop(val));
    }
    auto t1 = Clock::now();
    double op_ns = chrono::duration_cast<Ms>(t1 - t0).count() * 1000.0 / (N * 2);
    cout << left << setw(20) << "RingBuffer op"
         << setw(14) << fixed << setprecision(1) << op_ns << " ns/op (push+pop)" << endl;
}
void run_shm_bench() {
    ShmPool pool;
    char name[64];
    snprintf(name, sizeof(name), "/pp_bench_%d", getpid());
        if (!pool.create(name, 16777216)) {
        cout << "  SHM bench skipped (create failed)" << endl;
        return;
    }
   static constexpr int N = 100000;
   vector<ShmPool::Block> blocks(N);
    auto t0 = Clock::now();
   for (int i = 0; i < N; ++i) blocks[i] = pool.allocate(128);
    auto t1 = Clock::now();
    for (int i = 0; i < N; ++i) {
        void* p = pool.ptr(blocks[i]);
        if (p) memset(p, 0xAB, 128);
     }
    auto t2 = Clock::now();
   double alloc_ns = chrono::duration_cast<Ms>(t1 - t0).count() * 1000.0 / N;
    double write_ns = chrono::duration_cast<Ms>(t2 - t1).count() * 1000.0 / N;
   cout << left << setw(20) << "ShmPool alloc"
         << setw(14) << fixed << setprecision(1) << alloc_ns << " ns/op" << endl;
    cout << left << setw(20) << "ShmPool write"
         << setw(14) << fixed << setprecision(1) << write_ns << " ns/op" << endl;
    pool.destroy();
}
int main(int argc, char* argv[]) {
    int n_workers = 4;
    int n_tasks = 100000;
    if (argc > 1) n_workers = atoi(argv[1]);
    if (argc > 2) n_tasks = atoi(argv[2]);
     Logger::instance().init("", PP_LOG_OFF, false);
    cout << endl << "================================================================" << endl;
    cout << "  PROCESS POOL BENCHMARK v2.0" << endl;
    cout << "  workers=" << n_workers << "  tasks=" << n_tasks << "  cores=" << sysconf(_SC_NPROCESSORS_ONLN) << endl;
    cout << "================================================================" << endl;
    cout << endl << "--- RING BUFFER (lock-free) ---" << endl;
    run_ring_buffer_bench();
    cout << endl << "--- SHARED MEMORY POOL ---" << endl;
    run_shm_bench();
    cout << endl << "--- THROUGHPUT (tasks/sec) ---" << endl;
    cout << left << setw(20) << "BENCHMARK"
         << right << setw(10) << "TASKS"
        << setw(14) << "TOTAL/s"
         << setw(14) << "SUBMIT/s"
         << setw(14) << "SUBMIT(us)"
         << setw(14) << "TIME(s)" << endl;
    cout << string(86, '-') << endl;
    {
        ProcessPool pool(Config().set_workers(n_workers).set_log_level(PP_LOG_OFF));
        pool.init(); pool.start();
        run_throughput_bench(pool, nop_task, "nop (overhead)",   n_tasks, sizeof(BenchArg));
        run_throughput_bench(pool, cpu_task, "cpu (1000 sqrt)",  n_tasks / 10, sizeof(BenchArg));
         pool.stop();
    }
    {
        ProcessPool pool(Config().set_workers(n_workers).set_log_level(PP_LOG_OFF));
       pool.init(); pool.start();
        run_throughput_bench(pool, io_task, "io (100us sleep)",  min(n_tasks, 5000), sizeof(BenchArg));
        pool.stop();
    }
     cout << endl << "--- LATENCY (us, sequential submit+wait) ---" << endl;
   cout << left << setw(20) << "BENCHMARK"
         << right << setw(10) << "TASKS"
         << setw(14) << "P50"
         << setw(14) << "P95"
         << setw(14) << "P99"
         << setw(14) << "MAX" << endl;
    cout << string(86, '-') << endl;
    {
         ProcessPool pool(Config().set_workers(n_workers).set_log_level(PP_LOG_OFF));
        pool.init(); pool.start();
        run_latency_bench(pool, nop_task, "nop latency", min(n_tasks, 1000));
        pool.stop();
   }
    {
        ProcessPool pool(Config().set_workers(n_workers * 2).set_log_level(PP_LOG_OFF));
        pool.init(); pool.start();
        run_latency_bench(pool, nop_task, "nop latency x2w", min(n_tasks, 1000));
        pool.stop();
    }
    cout << endl << "--- SCALABILITY (nop tasks/sec vs workers) ---" << endl;
    cout << left << setw(14) << "WORKERS"
         << right << setw(16) << "THROUGHPUT/s"
         << setw(16) << "PER_WORKER/s"
         << setw(14) << "EFF%" << endl;
     cout << string(60, '-') << endl;
    double base_tp = 0;
    for (int w = 1; w <= n_workers; w *= 2) {
        ProcessPool pool(Config().set_workers((size_t)w).set_log_level(PP_LOG_OFF));
        pool.init(); pool.start();
        int nt = min(n_tasks, 50000);
        vector<BenchArg> args(nt);
        for (int i = 0; i < nt; ++i) args[i].id = i;
        auto t0 = Clock::now();
        for (int i = 0; i < nt; ++i) pool.submit(nop_task, &args[i], sizeof(BenchArg));
         pool.wait_all(30000);
        auto t1 = Clock::now();
        double tp = nt / chrono::duration_cast<Sec>(t1 - t0).count();
         if (w == 1) base_tp = tp;
        cout << left << setw(14) << w
              << right << setw(16) << fixed << setprecision(0) << tp
             << setw(16) << setprecision(0) << tp / w
             << setw(13) << setprecision(1) << (base_tp > 0 ? tp / (base_tp * w) * 100 : 0) << endl;
        pool.stop();
     }
    cout << endl << "DONE" << endl;
    return 0;
}
