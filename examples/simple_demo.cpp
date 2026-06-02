#include "process_pool/process_pool.hpp"
#include <iostream>
#include <unistd.h>
using namespace std;
using namespace process_pool;
int my_task(void* arg){
    int* val = (int*)arg;
    int n = val ? *val : 1;
    usleep(100000);
    return n * n;
}
int main(){
    Config cfg;
    cfg.set_workers(4).set_log_level(PP_LOG_OFF);
    ProcessPool pool(cfg);
    pool.init();
    pool.start();
    cout << "pool started with " << pool.worker_count() << " workers" << endl;
    int data[10];
    TaskId ids[10];
    for(int i = 0; i < 10; ++i){
        data[i] = i + 1;
        ids[i] = pool.submit(my_task, &data[i], sizeof(int));
        cout << "submitted task " << ids[i] << " with arg=" << data[i] << endl;
    }
    cout << "pending: " << pool.pending() << " active: " << pool.active() << endl;
    pool.wait_all();
    for(int i = 0; i < 10; ++i){
        TaskResult r = pool.result(ids[i]);
        cout << "task " << ids[i] << " result: ret=" << r.ret << " err=" << r.err << endl;
    }
    pool.stop();
    cout << "done" << endl;
    return 0;
}
