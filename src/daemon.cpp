#include "process_pool/error.hpp"
#include "process_pool/logger.hpp"
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <cstdlib>
#include <csignal>
using namespace std;
namespace process_pool {
bool daemonize(const string& pid_file){
    pid_t pid = fork();
    if(pid < 0) return false;
    if(pid > 0) _exit(0);
    if(setsid() < 0) return false;
    signal(SIGHUP, SIG_IGN);
    pid = fork();
    if(pid < 0) return false;
    if(pid > 0) _exit(0);
    umask(0);
    int fd = open("/dev/null", O_RDWR);
    if(fd >= 0){
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if(fd > 2) close(fd);
    }
    if(!pid_file.empty()){
        FILE* f = fopen(pid_file.c_str(), "w");
        if(f){ fprintf(f, "%d\n", getpid()); fclose(f); }
    }
    return true;
}
}
