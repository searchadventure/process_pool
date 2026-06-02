#include "process_pool/process_pool.hpp"
#include <iostream>
#include <cassert>
#include <unistd.h>
using namespace std;
using namespace process_pool;
static int add_one(void* arg){ int* v = (int*)arg; return *v + 1; }
static int sleep_task(void* arg){ usleep(50000); return 42; }
int main(){
    Logger::instance().init("", PP_LOG_OFF, false);
    Config cfg;
    cfg.set_workers(2).set_log_level(PP_LOG_OFF);
    ProcessPool pool(cfg);
    assert(pool.init());
    assert(pool.start());
    assert(pool.running());
    assert(pool.worker_count() == 2);
    int val = 100;
    TaskId id1 = pool.submit(add_one, &val, sizeof(int));
    assert(id1 > 0);
    assert(pool.wait(id1, 5000));
    TaskResult r1 = pool.result(id1);
    assert(r1.ok());
    assert(r1.ret == 101);
    cout << "PASS: basic submit/result" << endl;
    int vals[10]; TaskId ids[10];
    for(int i = 0; i < 10; ++i){ vals[i] = i; ids[i] = pool.submit(sleep_task, &vals[i], sizeof(int)); }
    assert(pool.wait_all(10000));
    for(int i = 0; i < 10; ++i){ TaskResult r = pool.result(ids[i]); assert(r.ret == 42); }
    cout << "PASS: 10 parallel tasks" << endl;
    TaskId big_id = pool.submit(add_one, &val, sizeof(int));
    assert(pool.wait(big_id, 5000));
    assert(pool.result(big_id).ok());
    cout << "PASS: sequential submit" << endl;
    pool.stop();
    assert(!pool.running());
    cout << "PASS: shutdown" << endl;
    cout << "ALL TESTS PASSED" << endl;
    return 0;
}
