#include "process_pool/process_pool.hpp"
#include <iostream>
#include <cstring>
#include <unistd.h>
using namespace std;
using namespace process_pool;
struct EchoArg{ int conn_id; char msg[256]; };
int echo_worker(void* arg){
    EchoArg* ea = (EchoArg*)arg;
    if(!ea) return -1;
    return ea->conn_id;
}
int main(){
    Config cfg;
    cfg.set_workers(8).set_log_level(PP_LOG_OFF);
    ProcessPool pool(cfg);
    pool.init();
    pool.start();
    cout << "echo server pool started, " << pool.worker_count() << " workers" << endl;
    EchoArg args[20];
    TaskId ids[20];
    for(int i = 0; i < 20; ++i){
        args[i].conn_id = i + 1;
        snprintf(args[i].msg, sizeof(args[i].msg), "hello from connection %d", i + 1);
        ids[i] = pool.submit(echo_worker, &args[i], sizeof(EchoArg));
    }
    pool.wait_all();
    for(int i = 0; i < 20; ++i){
        TaskResult r = pool.result(ids[i]);
        cout << "conn " << (i + 1) << ": result=" << r.ret << endl;
    }
    pool.stop();
    return 0;
}
