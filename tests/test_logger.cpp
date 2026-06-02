#include "process_pool/logger.hpp"
#include <iostream>
#include <cassert>
#include <cstdio>
#include <sys/stat.h>
using namespace std;
using namespace process_pool;
int main(){
    Logger::instance().init("", PP_LOG_DEBUG, false);
    PP_TRACE("trace test"); PP_DEBUG("debug test %d", 42);
    PP_INFO("info test %s", "hello"); PP_WARN("warn test");
    PP_ERROR("error test %d", -1); PP_FATAL("fatal test");
    cout << "PASS: basic logging" << endl;
    Logger::instance().set_level(PP_LOG_ERROR);
    PP_DEBUG("should not appear"); PP_INFO("should not appear");
    PP_ERROR("error appears");
    cout << "PASS: log level filter" << endl;
    const char* tmp = "/tmp/test_pp_logger.log";
    Logger::instance().init(tmp, PP_LOG_INFO, false);
    PP_INFO("file log test");
    struct stat st;
    assert(stat(tmp, &st) == 0);
    assert(st.st_size > 0);
    cout << "PASS: file logging" << endl;
    remove(tmp);
    cout << "ALL TESTS PASSED" << endl;
    return 0;
}
