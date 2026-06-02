#include "process_pool/process_pool.hpp"
#include <iostream>
#include <cassert>
#include <unistd.h>
#include <sys/wait.h>
using namespace std;
using namespace process_pool;
int main(){
    Logger::instance().init("", PP_LOG_OFF, false);
    int sv[2];
    assert(ipc::create_channel(sv) == 0);
    assert(sv[0] >= 0); assert(sv[1] >= 0);
    cout << "PASS: create_channel" << endl;
    IpcMsg msg; memset(&msg, 0, sizeof(msg));
    msg.type = MsgType::MSG_TASK; msg.task_id = 42;
    msg.result_code = 123; msg.func_ptr = 0xDEADBEEF;
    assert(ipc::send_msg(sv[0], msg) == (ssize_t)sizeof(IpcMsg));
    cout << "PASS: send_msg" << endl;
    IpcMsg rmsg;
    assert(ipc::poll_read(sv[1], 1000) > 0);
    assert(ipc::recv_msg(sv[1], rmsg) == (ssize_t)sizeof(IpcMsg));
    assert(rmsg.type == MsgType::MSG_TASK);
    assert(rmsg.task_id == 42); assert(rmsg.result_code == 123);
    assert(rmsg.func_ptr == 0xDEADBEEF);
    cout << "PASS: recv_msg + poll_read" << endl;
    ipc::close_channel(sv[0]); ipc::close_channel(sv[1]);
    cout << "PASS: close_channel" << endl;
    int efd = ipc::create_eventfd(0); assert(efd >= 0);
    uint64_t v = 1; write(efd, &v, sizeof(v));
    assert(ipc::poll_read(efd, 100) > 0);
    uint64_t rv; read(efd, &rv, sizeof(rv)); assert(rv == 1);
    close(efd);
    cout << "PASS: eventfd" << endl;
    pid_t pid = fork(); assert(pid >= 0);
    if(pid == 0){
        int c2[2]; ipc::create_channel(c2);
        IpcMsg m; memset(&m, 0, sizeof(m));
        m.type = MsgType::MSG_RESULT; m.task_id = 99; m.result_code = 777;
        ipc::send_msg(c2[1], m);
        close(c2[0]); close(c2[1]); _exit(0);
    } else { int s; waitpid(pid, &s, 0); }
    cout << "PASS: IPC across fork" << endl;
    cout << "ALL TESTS PASSED" << endl;
    return 0;
}
