#include "process_pool/process_pool.hpp"
#include "process_pool/logger.hpp"
#include "process_pool/error.hpp"
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <csignal>
using namespace std;
namespace process_pool {
void worker_entry(int sock_fd, int worker_id){
    signal(SIGPIPE, SIG_IGN);
    PP_INFO("worker %d started pid=%d fd=%d", worker_id, getpid(), sock_fd);
    IpcMsg msg;
    while(true){
        ssize_t n = ipc::recv_msg(sock_fd, msg);
        if(n <= 0){
            if(n == 0){ PP_INFO("worker %d eof exiting", worker_id); break; }
            if(errno == EAGAIN || errno == EWOULDBLOCK){ usleep(1000); continue; }
            if(errno == EINTR) continue;
            PP_INFO("worker %d error %s exiting", worker_id, strerror(errno));
            break;
        }
        if(msg.type == MsgType::MSG_QUIT){
            PP_INFO("worker %d quit", worker_id);
            break;
        }
        if(msg.type == MsgType::MSG_TASK){
            TaskFunc func = nullptr;
            memcpy(&func, &msg.func_ptr, sizeof(func));
            void* arg = msg.data_len > 0 ? (void*)msg.data : nullptr;
            int ret = 0;
            int err = 0;
            if(func){
                ret = func(arg);
            } else {
                err = -1;
            }
            IpcMsg result;
            memset(&result, 0, sizeof(result));
            result.type = MsgType::MSG_RESULT;
            result.task_id = msg.task_id;
            result.result_code = ret;
            result.error_code = err;
            result.data_len = 0;
            ipc::send_msg(sock_fd, result);
        }
        else if(msg.type == MsgType::MSG_BATCH){
            uint32_t cnt = msg.batch_count;
            TaskFunc* funcs = (TaskFunc*)msg.data;
            void** args = (void**)(funcs + cnt);
            for(uint32_t i = 0; i < cnt && i < 64; ++i){
                int ret = 0;
                int err = 0;
                if(funcs[i]){ ret = funcs[i](args[i]); }
                else { err = -1; }
                IpcMsg result;
                memset(&result, 0, sizeof(result));
                result.type = MsgType::MSG_RESULT;
                result.task_id = msg.task_id + i;
                result.result_code = ret;
                result.error_code = err;
                ipc::send_msg(sock_fd, result);
            }
        }
    }
    close(sock_fd);
    _exit(0);
}
}
