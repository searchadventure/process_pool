# Process Pool API 文档 (v2.0)

## 类型定义

### TaskFunc

```cpp
using TaskFunc = int (*)(void*);
```

用户定义的任务函数指针。签名 `int(void*)`，在 Worker 进程中执行。
必须是普通函数或静态函数。fork 后父子进程共享代码段（text），函数指针在两边地址一致。

### TaskId

```cpp
using TaskId = uint64_t;
```

任务唯一标识符。进程池内单增，从 1 开始。返回 0 表示提交失败（队列满或池未启动）。

### Task

```cpp
struct Task {
    TaskId id;
    TaskFunc func;
    void* arg;           // 参数指针（仅提交时有效，会被序列化拷贝）
    uint32_t arg_size;   // 参数字节大小，上限 4048（内联）或通过共享内存
    int timeout_ms;      // 超时毫秒，-1 使用池默认值
    Task();
    Task(TaskId tid, TaskFunc f, void* a, uint32_t sz = 0, int t = -1);
};
```

### TaskResult

```cpp
struct TaskResult {
    TaskId id;
    int ret;   // 函数返回值（func 的 return 值）
    int err;   // 错误码，0 = 正常执行
    bool ok() const;  // ret==0 && err==0
};
```

### TaskBatch

```cpp
struct TaskBatch {
    Task* tasks;
    uint32_t count;
};
```

批量任务结构。用于 MSG_BATCH 协议模式（预留）。

### TaskPriority

```cpp
enum class TaskPriority : uint8_t {
    LOW = 0, NORMAL = 1, HIGH = 2, CRITICAL = 3
};
```

任务优先级枚举（预留，当前队列为 FIFO）。

### TaskCallback

```cpp
using TaskCallback = void (*)(const TaskResult&, void*);
```

结果回调。入参为 TaskResult 和用户自定义 ctx 指针。在 master 线程中同步调用，不应阻塞。

---

## Config

```cpp
struct Config {
    size_t num_workers = 4;               // Worker 进程数
    size_t max_tasks_per_worker = 0;      // 每 Worker 最大任务数，0=无限制
    size_t task_queue_size = 4096;        // Ring Buffer 容量（必须为 2^n）
    int task_timeout_ms = 5000;           // 默认任务超时
    int worker_idle_timeout_ms = 60000;   // Worker 空闲超时
    int epoll_timeout_ms = 50;            // epoll_wait 超时间隔
    int poll_timeout_ms = 50;             // fallback poll 超时
    bool daemonize = false;               // 守护进程化
    string pid_file;                      // PID 文件路径
    string log_file;                      // 日志文件路径
    int log_level = 2;                    // 日志级别 0-6
    bool log_to_stdout = true;            // 是否输出 stdout
    string worker_name = "pp_worker";     // Worker 进程名（预留）
    bool cpu_affinity = false;            // CPU 亲和性开关
    int affinity_base = 0;               // 亲和性起始核心号
    bool use_shm = true;                  // 共享内存开关
    size_t shm_pool_size = 16777216;      // 共享内存池大小（16MB）
    int shm_key_base = 0x7000;            // shm key 基址
    size_t ring_buffer_size = 4096;       // Ring Buffer 槽位数
    int max_restart_interval_ms = 1000;   // Worker 重启退避上限
    int graceful_timeout_ms = 10000;      // 优雅关闭超时
};
```

链式配置：

```cpp
Config cfg = Config()
    .set_workers(8)
    .set_cpu_affinity(true, 0)
    .set_shm(true, 32 * 1024 * 1024)
    .set_log_level(PP_LOG_WARN);
```

可链式方法一览：

| 方法 | 说明 |
|------|------|
| `.set_workers(n)` | Worker 数 |
| `.set_task_timeout(ms)` | 超时 |
| `.set_queue_size(n)` | 队列容量 |
| `.set_daemon(bool)` | 守护进程 |
| `.set_pid_file(path)` | PID 文件 |
| `.set_log_file(path)` | 日志文件 |
| `.set_log_level(lvl)` | 日志级别 |
| `.set_cpu_affinity(bool, base)` | 亲和性 + 起始核 |
| `.set_shm(bool, size)` | 共享内存 + 大小 |
| `.set_ring_size(n)` | Ring Buffer 槽数 |

---

## ProcessPool

```cpp
class ProcessPool {
public:
    ProcessPool();
    explicit ProcessPool(const Config& cfg);
    ~ProcessPool();

    bool init();
    bool init(const Config& cfg);
    bool start();
    void stop();
    void shutdown();   // = stop()

    TaskId submit(TaskFunc func, void* arg = nullptr,
                  uint32_t arg_size = 0,
                  int timeout_ms = -1,
                  TaskCallback cb = nullptr,
                  void* cb_arg = nullptr);

    TaskId submit(const Task& task,
                  TaskCallback cb = nullptr,
                  void* cb_arg = nullptr);

    bool wait(TaskId id, int timeout_ms = -1);
    bool wait_all(int timeout_ms = -1);
    TaskResult result(TaskId id);
    vector<TaskResult> results();

    size_t pending() const;
    size_t active() const;
    size_t worker_count() const;
    bool running() const;
    Config& config();
};
```

### 生命周期

```
pool.init(cfg)  →  pool.start()  →  [submit / wait / result]  →  pool.stop()
```

- `init()` / `init(cfg)`：设置配置，初始化 Logger，注册信号处理器。可多次调用更新配置。
- `start()`：fork Worker，创建 epoll/eventfd/signalfd/shm，启动 dispatch 和 master 线程，设置 CPU 亲和性。成功返回 true。失败自动 stop。
- `stop()`：发送 MSG_QUIT → eventfd 唤醒 → join 线程 → reap 子进程 → 关闭 fd → 销毁 shm。
- `shutdown()`：等同于 `stop()`。
- 析构自动调用 `shutdown()`。

### submit — 提交任务

```cpp
pool.submit(my_func, &data, sizeof(data), 5000, my_callback, &ctx);
//           func     arg    arg_size    timeout  callback    cb_arg
```

- **func**：`int (*)(void*)`，必填。
- **arg**：参数指针，提交时 master 侧有效，会被序列化拷贝到 IPC 消息。
- **arg_size**：参数字节数。<= 4048 走内联拷贝；> 4048 且 enable shm 时走共享内存（预留）。
- **timeout_ms**：-1 使用 `cfg.task_timeout_ms`。
- **cb / cb_arg**：异步回调，结果到达时在 master 线程调用。为 nullptr 则不回调。

返回值：TaskId > 0 成功，== 0 失败（pool 未启动或 ring buffer 满）。

### wait — 等待结果

```cpp
bool ok = pool.wait(id, 3000);
```

轮询等待指定 task 完成，timeout_ms = -1 使用池默认值。返回 true 表示结果就绪。

```cpp
bool ok = pool.wait_all(10000);
```

等待所有已提交任务执行完毕 + 队列空 + 所有 Worker 空闲。

### result — 获取结果

```cpp
TaskResult r = pool.result(id);           // 单任务
vector<TaskResult> all = pool.results();  // 全部
```

`result()` 返回对应 TaskResult，若未完成则返回默认空值（id=0）。`results()` 返回当前所有已完成结果快照。

### 状态查询

```cpp
size_t n = pool.pending();      // Ring Buffer 中待分发任务数
size_t n = pool.active();       // 正在执行任务数
size_t n = pool.worker_count(); // Worker 进程总数
bool r = pool.running();        // 是否运行中
Config& c = pool.config();      // 获取配置引用（启动后可读）
```

---

## 高性能组件

### RingBuffer<T, N>

```cpp
RingBuffer<int, 4096> rb;
rb.try_push(42);           // 无锁入队，满返回 false
int v;
rb.try_pop(v);             // 无锁出队，空返回 false
size_t sz = rb.size();     // 队列长度
bool e = rb.empty();
bool f = rb.full();
size_t cap = rb.capacity();
```

基于 CAS 的 lock-free 环形队列。**N 必须为 2 的幂**。head/tail 各占独立 cache line（alignas(64)）避免 false sharing。

### ShmPool

```cpp
ShmPool pool;
pool.create("/my_shm", 16777216);        // 创建 16MB 共享内存池
ShmPool::Block b = pool.allocate(4096);  // 原子分配 4KB
void* p = pool.ptr(b);                   // 获取地址
memset(p, 0, b.size);
pool.destroy();                          // munmap + close + shm_unlink
```

- `create(name, size)`：shm_open + ftruncate + mmap。若已存在则直接 open。
- `open(name, size)`：仅 open + mmap，不创建。
- `allocate(size)`：原子 fetch_add 分配，返回 `{offset, size}`。offset = UINT64_MAX 表示满。
- `ptr(block)`：offset → 虚拟地址。
- `destroy()`：释放全部资源。

---

## IPC 层

```cpp
namespace ipc {
    int create_channel(int sv[2]);           // socketpair(AF_UNIX, SOCK_STREAM|NONBLOCK|CLOEXEC)
    void close_channel(int fd);              // shutdown + close
    bool set_nonblocking(int fd);            // fcntl O_NONBLOCK
    int create_eventfd(unsigned int init=0); // eventfd(NONBLOCK|CLOEXEC|SEMAPHORE)
    int create_signalfd(const sigset_t* m);  // signalfd(NONBLOCK|CLOEXEC)
    ssize_t send_msg(int fd, const IpcMsg&); // sendmsg + iovec
    ssize_t recv_msg(int fd, IpcMsg&);       // recvmsg + iovec
    int poll_read(int fd, int timeout_ms);   // poll(POLLIN)
}
```

- socketpair 创建时自动设置 SO_SNDBUF/SO_RCVBUF = 256KB。
- send_msg / recv_msg 使用 `sendmsg` / `recvmsg` + `struct iovec`，单次系统调用传输完整 IpcMsg。
- eventfd 用于 master 线程唤醒，SEMAPHORE 模式保证每次 read 只消耗一个事件。
- signalfd 将 SIGTERM/SIGINT/SIGQUIT/SIGCHLD 融入 epoll 事件循环。

### IpcMsg

```cpp
struct IpcMsg {
    MsgType type;          // 4B  消息类型
    TaskId task_id;        // 8B  任务 ID
    int timeout_ms;        // 4B  超时
    int result_code;       // 4B  函数返回值
    int error_code;        // 4B  错误码
    uint32_t data_len;     // 4B  内联数据长度
    uint64_t func_ptr;     // 8B  函数指针（64bit 系统）
    uint32_t batch_count;  // 4B  批量任务数
    uint32_t shm_offset_lo;// 4B  共享内存偏移低32位
    uint32_t shm_offset_hi;// 4B  共享内存偏移高32位
    uint32_t shm_size;     // 4B  共享内存块大小
    char data[4048];       // 内联参数数据区
};
```

消息类型：

| 值 | 类型 | 方向 | 说明 |
|----|------|------|------|
| 1 | MSG_TASK | M→W | 单任务分发 |
| 2 | MSG_RESULT | W→M | 结果返回 |
| 3 | MSG_QUIT | M→W | 通知退出 |
| 4 | MSG_ACK | W→M | 确认（预留） |
| 5 | MSG_BATCH | M→W | 批量任务（预留） |

---

## 日志

```cpp
#define PP_TRACE(fmt, ...)   // level 0
#define PP_DEBUG(fmt, ...)   // level 1
#define PP_INFO(fmt, ...)    // level 2
#define PP_WARN(fmt, ...)    // level 3
#define PP_ERROR(fmt, ...)   // level 4
#define PP_FATAL(fmt, ...)   // level 5
#define PP_LOG_OFF  6        // 关闭
```

```cpp
Logger::instance().init("/var/log/app.log", PP_LOG_INFO, true, 65536);
//                       path                  level       stdout  ring_sz
Logger::instance().set_level(PP_LOG_WARN);
int lvl = Logger::instance().get_level();
```

- 时间戳精度：毫秒（`clock_gettime(CLOCK_REALTIME)`）。
- ring_sz：文件流缓冲区大小（setvbuf _IOFBF）。
- `level` 为 `atomic<int>`，多线程安全读写。

---

## 错误处理

```cpp
enum class ErrorCode : int {
    OK = 0,
    ERR_SYSTEM = -1,           // 系统错误（查 errno）
    ERR_FORK_FAILED = -2,      // fork 失败
    ERR_PIPE_FAILED = -3,      // pipe 失败
    ERR_SOCKET_FAILED = -4,    // socket 失败
    ERR_WORKER_DIED = -5,      // Worker 异常退出
    ERR_TASK_REJECTED = -6,    // 任务被拒绝
    ERR_TIMEOUT = -7,          // 超时
    ERR_INVALID_ARG = -8,      // 参数无效
    ERR_NOT_INITIALIZED = -9,  // 未初始化
    ERR_ALREADY_RUNNING = -10, // 已运行
    ERR_NO_WORKERS = -11,      // 无可用 Worker
    ERR_DAEMON_FAILED = -12,   // 守护进程化失败
    ERR_SIGNAL_FAILED = -13,   // 信号注册失败
    ERR_WOULD_BLOCK = -14,     // 非阻塞操作
    ERR_BAD_MSG = -15,         // 消息损坏
    ERR_SHUTDOWN = -16,        // 正在关闭
    ERR_EPOLL_FAILED = -17,    // epoll 操作失败
    ERR_EVENTFD_FAILED = -18,  // eventfd 失败
    ERR_SIGNALFD_FAILED = -19, // signalfd 失败
    ERR_SHM_FAILED = -20,      // 共享内存失败
    ERR_MMAP_FAILED = -21,     // mmap 失败
    ERR_AFFINITY_FAILED = -22, // CPU 亲和性失败
    ERR_NUMA_FAILED = -23,     // NUMA 失败
    ERR_RING_FULL = -24,       // Ring Buffer 满
    ERR_RING_EMPTY = -25,      // Ring Buffer 空
    ERR_OOM = -26,             // 内存不足
    ERR_QUEUE_FULL = -27,      // 任务队列满
};

class Error : public std::exception {
    const char* what() const noexcept;   // "[code] message"
    ErrorCode code() const noexcept;     // 错误码
    static Error from_errno(prefix);     // 从 errno 构造
};

const char* error_str(ErrorCode code);   // 错误码→字符串
```

---

## 守护进程

```cpp
bool ok = daemonize("/var/run/app.pid");
```

双 fork + setsid + umask(0) + stdin/stdout/stderr → /dev/null + 写 PID 文件。

---

## 完整示例

```cpp
#include "process_pool/process_pool.hpp"
using namespace std;
using namespace process_pool;

struct Work { int a, b; };
int add(void* arg) {
    Work* w = (Work*)arg;
    return w->a + w->b;
}

int main() {
    Config cfg = Config()
        .set_workers(4)
        .set_cpu_affinity(true)
        .set_log_level(PP_LOG_OFF);

    ProcessPool pool(cfg);
    pool.init();
    pool.start();

    Work w{3, 7};
    TaskId id = pool.submit(add, &w, sizeof(w));
    pool.wait(id);

    TaskResult r = pool.result(id);
    cout << "3+7=" << r.ret << endl;  // 3+7=10

    pool.stop();
}
```
