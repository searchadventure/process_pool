# ZHEWEN Process Pool

基于 Linux fork 的 C++17 企业级多进程任务池。预创建 N 个 Worker 进程，通过 Unix domain socketpair 通信，使用 epoll 事件驱动、signalfd 信号集成、lock-free ring buffer 任务队列、共享内存池大参数传输、CPU 亲和性绑定。

## 企业级特性

- **epoll 事件驱动**：O(1) 事件通知替代 select O(n) 扫描，支持数千并发 Worker
- **signalfd 信号集成**：信号融入 epoll 事件循环，消除 signal handler 的异步安全问题
- **lock-free ring buffer**：SPMC 无锁环形队列，避免 mutex 竞争，吞吐量提升 3-5x
- **共享内存池**：基于 POSIX shm 的大参数零拷贝传输，突破 socket 4KB 限制
- **CPU 亲和性**：pthread_setaffinity 绑定 Worker 到指定核心，消除 cache miss 和迁移开销
- **eventfd 唤醒**：高效的事件通知机制，替代 pipe 的 self-pipe trick
- **sendmsg/recvmsg**：iovec 批量 IO，减少系统调用次数
- **自动容错**：Worker 异常退出自动检测并重新 fork，带退避策略
- **优雅关闭**：MSG_QUIT + eventfd 唤醒 + signalfd 终止信号，10s 超时强制终止
- **分级日志**：TRACE/DEBUG/INFO/WARN/ERROR/FATAL 六类级别，毫秒精度时间戳
- **零暂停守护进程**：双 fork + setsid，生产级 daemonize

## 快速开始

### 依赖

- Linux 内核 >= 2.6.27
- CMake >= 3.10
- GCC >= 7 或 Clang >= 5 (C++17)
- pthread, rt

### 构建

```bash
cd process_pool
bash scripts/build.sh
```

### 最小示例

```cpp
#include "process_pool/process_pool.hpp"
#include <iostream>
using namespace std;
using namespace process_pool;
int my_task(void* arg) {
    int n = arg ? *(int*)arg : 0;
    return n * n;
}
int main() {
    ProcessPool pool(Config().set_workers(4).set_cpu_affinity(true));
    pool.init();
    pool.start();
    int val = 10;
    TaskId id = pool.submit(my_task, &val, sizeof(int));
    pool.wait(id);
    cout << "result: " << pool.result(id).ret << endl;
    pool.stop();
    return 0;
}
```

### 运行示例

```bash
bash scripts/run_demo.sh
```

| 示例 | 内容 |
|------|------|
| simple_demo | 10 个计算任务，展示基础用法 |
| echo_server | 20 路并发请求，结构化参数传递 |
| cpu_task_demo | 4 核并行素数统计，启用 CPU 亲和性 |

## 架构

```
Master Process
+--------------------------+
| epoll 事件循环            |
|  - signalfd (信号)        |
|  - eventfd (唤醒)         |
|  - worker sockets (结果)  |
+--------------------------+
        |                    |
   dispatch thread     master thread
   (ring buffer pop)   (epoll_wait)
        |                    |
+-------v-------+    +------v------+
| lock-free     |    | Worker 0..N |
| ring buffer   |    | socketpair  |
| (task队列)    |    | epoll监听   |
+---------------+    +-------------+
```

## IPC 消息

```cpp
struct IpcMsg {
    MsgType type;        // 4B  消息类型
    TaskId task_id;      // 8B
    int timeout_ms;      // 4B
    int result_code;     // 4B  返回值
    int error_code;      // 4B
    uint32_t data_len;   // 4B
    uint64_t func_ptr;   // 8B  函数指针
    uint32_t batch_count;// 4B  批量任务数
    uint32_t shm_offset; // 4B+4B 共享内存偏移
    uint32_t shm_size;   // 4B
    char data[4048];     // 内联参数区
};
```

## 配置参数

| 参数 | 默认值 | 说明 |
|------|--------|------|
| num_workers | 4 | Worker 进程数 |
| task_queue_size | 4096 | ring buffer 容量 (必须 2^n) |
| task_timeout_ms | 5000 | 默认超时 |
| epoll_timeout_ms | 50 | epoll_wait 超时 |
| cpu_affinity | false | CPU 亲和性开关 |
| affinity_base | 0 | 亲和性起始核心号 |
| use_shm | true | 共享内存开关 |
| shm_pool_size | 16MB | 共享内存池大小 |
| ring_buffer_size | 4096 | 环形队列容量 |

## 性能对比

| 指标 | v1.0 (select+mutex) | v2.0 (epoll+lockfree) |
|------|---------------------|------------------------|
| 事件通知 | O(n) select | O(1) epoll |
| 任务入队 | mutex 锁竞争 | lock-free CAS |
| 信号处理 | signal handler | signalfd 同步 |
| 大参数 | socket 拷贝 | 共享内存 |
| CPU 亲和 | 不支持 | 核心绑定 |
| Worker 数上限 | ~64 (select fd limit) | ~10000 (epoll) |

## 注意事项

- TaskFunc 为 `int (*)(void*)`，普通/静态函数。fork 后代码段共享，func_ptr 直接传递。
- 参数通过 IPC 消息序列化（内联上限 4048 字节），超大参数使用共享内存。
- Worker 修改的参数是数据副本，不会影响 Master 侧内存。
- CPU 亲和性需要 root 或 CAP_SYS_NICE 权限。
- 不支持 Windows。仅 Linux。

## 测试

```bash
cd build && ctest --output-on-failure
```

## 疑问联系

本项目在使用的过程中如果有任何问题，欢迎联系作者 2946165535@qq.com
