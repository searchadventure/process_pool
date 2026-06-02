#include "process_pool/process_pool.hpp"
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/eventfd.h>
#include <sys/signalfd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
#include <poll.h>
using namespace std;
namespace process_pool {
namespace ipc{
int create_channel(int sv[2]){
    if(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sv) < 0){
        PP_ERROR("socketpair failed: %s", strerror(errno));
        return -1;
    }
    int snd = 262144;
    setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &snd, sizeof(snd));
    setsockopt(sv[1], SOL_SOCKET, SO_SNDBUF, &snd, sizeof(snd));
    setsockopt(sv[0], SOL_SOCKET, SO_RCVBUF, &snd, sizeof(snd));
    setsockopt(sv[1], SOL_SOCKET, SO_RCVBUF, &snd, sizeof(snd));
    return 0;
}
void close_channel(int fd){
    if(fd >= 0){ shutdown(fd, SHUT_RDWR); close(fd); }
}
bool set_nonblocking(int fd){
    int flags = fcntl(fd, F_GETFL, 0);
    if(flags < 0) return false;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) >= 0;
}
int create_eventfd(unsigned int initval){
    int fd = eventfd(initval, EFD_NONBLOCK | EFD_CLOEXEC | EFD_SEMAPHORE);
    if(fd < 0) PP_ERROR("eventfd failed: %s", strerror(errno));
    return fd;
}
int create_signalfd(const sigset_t* mask){
    int fd = signalfd(-1, mask, SFD_NONBLOCK | SFD_CLOEXEC);
    if(fd < 0) PP_ERROR("signalfd failed: %s", strerror(errno));
    return fd;
}
ssize_t send_msg(int fd, const IpcMsg& msg){
    struct iovec iov;
    iov.iov_base = (void*)&msg;
    iov.iov_len = sizeof(msg);
    struct msghdr mhdr;
    memset(&mhdr, 0, sizeof(mhdr));
    mhdr.msg_iov = &iov;
    mhdr.msg_iovlen = 1;
    return sendmsg(fd, &mhdr, MSG_NOSIGNAL);
}
ssize_t recv_msg(int fd, IpcMsg& msg){
    struct iovec iov;
    iov.iov_base = &msg;
    iov.iov_len = sizeof(msg);
    struct msghdr mhdr;
    memset(&mhdr, 0, sizeof(mhdr));
    mhdr.msg_iov = &iov;
    mhdr.msg_iovlen = 1;
    return recvmsg(fd, &mhdr, MSG_DONTWAIT);
}
int poll_read(int fd, int timeout_ms){
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;
    return poll(&pfd, 1, timeout_ms);
}
}
}
