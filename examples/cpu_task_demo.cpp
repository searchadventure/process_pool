#include "process_pool/process_pool.hpp"
#include <iostream>
#include <cmath>
#include <unistd.h>
using namespace std;
using namespace process_pool;
struct PrimeArg{ int start; int end; };
int count_primes(void* arg){
    PrimeArg* pa = (PrimeArg*)arg;
    if(!pa) return -1;
    int cnt = 0;
    for(int n = pa->start; n <= pa->end; ++n){
        if(n < 2) continue;
        bool is_prime = true;
        int limit = (int)sqrt(n);
        for(int d = 2; d <= limit; ++d){
            if(n % d == 0){ is_prime = false; break; }
        }
        if(is_prime) ++cnt;
    }
    return cnt;
}
int main(){
    Config cfg;
    cfg.set_workers(4).set_log_level(PP_LOG_OFF).set_cpu_affinity(true, 0);
    ProcessPool pool(cfg);
    pool.init();
    pool.start();
    int total_range = 100000;
    int chunk = total_range / 4;
    PrimeArg args[4];
    TaskId ids[4];
    for(int i = 0; i < 4; ++i){
        args[i].start = i * chunk + 1;
        args[i].end = (i + 1) * chunk;
        ids[i] = pool.submit(count_primes, &args[i], sizeof(PrimeArg));
        cout << "submitted range [" << args[i].start << ", " << args[i].end << "]" << endl;
    }
    pool.wait_all();
    int total = 0;
    for(int i = 0; i < 4; ++i){
        TaskResult r = pool.result(ids[i]);
        cout << "range [" << args[i].start << ", " << args[i].end << "]: " << r.ret << " primes" << endl;
        total += r.ret;
    }
    cout << "total primes in [1, " << total_range << "]: " << total << endl;
    pool.stop();
    return 0;
}
