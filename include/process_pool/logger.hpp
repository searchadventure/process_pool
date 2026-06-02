#pragma once
#include <string>
#include <cstdio>
#include <cstdarg>
#include <ctime>
#include <cstring>
#include <sys/time.h>
#include <atomic>
#define PP_LOG_TRACE 0
#define PP_LOG_DEBUG 1
#define PP_LOG_INFO  2
#define PP_LOG_WARN  3
#define PP_LOG_ERROR 4
#define PP_LOG_FATAL 5
#define PP_LOG_OFF   6
namespace process_pool {
using std::string;
using std::atomic;
class Logger{
public:
    static Logger& instance(){
        static Logger l;
        return l;
    }
    void init(const string& path = "", int lvl = PP_LOG_INFO, bool use_stdout = true, size_t rsz = 65536){
        level.store(lvl, std::memory_order_release);
        to_stdout = use_stdout;
        if(!path.empty()){
            fp = fopen(path.c_str(), "a");
            if(fp) setvbuf(fp, nullptr, _IOFBF, rsz);
        }
    }
    void set_level(int lvl){
        level.store(lvl, std::memory_order_release);
    }
    int get_level() const{
        return level.load(std::memory_order_acquire);
    }
    void log(int lvl, const char* fmt, ...) __attribute__((format(printf, 3, 4))){
        if(lvl < level.load(std::memory_order_acquire)) return;
        va_list ap;
        va_start(ap, fmt);
        vlog(lvl, fmt, ap);
        va_end(ap);
    }
    Logger() : level(PP_LOG_INFO), to_stdout(true), fp(nullptr){
    }
    ~Logger(){
        if(fp && fp != stdout && fp != stderr) fclose(fp);
    }
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
private:
    void vlog(int lvl, const char* fmt, va_list ap){
        char buf[8192];
        struct timespec ts;
        struct tm tm_buf;
        clock_gettime(CLOCK_REALTIME, &ts);
        localtime_r(&ts.tv_sec, &tm_buf);
        int n = snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d.%03ld [%s] ",
            tm_buf.tm_year+1900, tm_buf.tm_mon+1, tm_buf.tm_mday,
            tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec,
            ts.tv_nsec/1000000, level_str(lvl));
        n += vsnprintf(buf+n, sizeof(buf)-n-2, fmt, ap);
        n += snprintf(buf+n, sizeof(buf)-n, "\n");
        if(to_stdout && !fp){
            fwrite(buf, 1, n, stdout);
            fflush(stdout);
        }
        if(fp) fwrite(buf, 1, n, fp);
    }
    static const char* level_str(int lvl){
        switch(lvl){
        case PP_LOG_TRACE: return "TRACE";
        case PP_LOG_DEBUG: return "DEBUG";
        case PP_LOG_INFO:  return "INFO ";
        case PP_LOG_WARN:  return "WARN ";
        case PP_LOG_ERROR: return "ERROR";
        case PP_LOG_FATAL: return "FATAL";
        default: return "UNKN ";
        }
    }
    atomic<int> level;
    bool to_stdout;
    FILE* fp;
};
#define PP_TRACE(fmt, ...) process_pool::Logger::instance().log(PP_LOG_TRACE, fmt, ##__VA_ARGS__)
#define PP_DEBUG(fmt, ...) process_pool::Logger::instance().log(PP_LOG_DEBUG, fmt, ##__VA_ARGS__)
#define PP_INFO(fmt, ...)  process_pool::Logger::instance().log(PP_LOG_INFO,  fmt, ##__VA_ARGS__)
#define PP_WARN(fmt, ...)  process_pool::Logger::instance().log(PP_LOG_WARN,  fmt, ##__VA_ARGS__)
#define PP_ERROR(fmt, ...) process_pool::Logger::instance().log(PP_LOG_ERROR, fmt, ##__VA_ARGS__)
#define PP_FATAL(fmt, ...) process_pool::Logger::instance().log(PP_LOG_FATAL, fmt, ##__VA_ARGS__)
}
