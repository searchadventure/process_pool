# Process Pool 架构设计 (v2.0 企业级)

## 概述

v2.0 重构后采用 epoll 事件驱动 + lock-free 数据结构 + 共享内存的纯异步架构。

## 架构图

```
+----------------------------+
|        Master Process       |
| +------------------------+ |
| |    epoll 事件循环       | |
| |  - signalfd: 信号处理  | |
| |  - eventfd: 唤醒通知   | |
| |  - worker fd: 结果接收 | |
| +------------------------+ |
|          |                  |
|  +-------+-------+         |
|  | dispatch线程  |         |
|  | ring buffer   |         |
|  | (lock-free)   |         |
|  +-------+-------+         |
+----------+-----------------+
           | socketpair
           |
+----------v-----------------+
|    Worker 0..N (fork)      |
|  +-----------------------+ |
|  | 循环 recv IpcMsg      | |
|  | 读 func_ptr + data    | |
|  | 执行 func(arg)        | |
|  | send IpcMsg 结果      | |
|  +-----------------------+ |
+----------------------------+
```

## 核心流程

### 初始化

1. 解析 Config（工人数、亲和性、共享内存等）
2. 初始化 Logger（毫秒级时间戳）
3. 注册信号处理器（SIGTERM/SIGINT/SIGQUIT）

### 启动

1. 可选：daemonize（双 fork + setsid）
2. 创建 epoll_fd
3. 创建 event_fd，加入 epoll
4. 创建 signal_fd（阻塞 SIGTERM/SIGINT/SIGQUIT/SIGCHLD），加入 epoll
5. 可选：创建共享内存池（shm_open + mmap）
6. fork N 个 Worker，建立 socketpair 并加入 epoll
7. 可选：设置 CPU 亲和性
8. 启动 dispatch 线程（从 ring buffer 取任务）
9. 启动 master 线程（epoll_wait 事件循环）

### 任务提交流程

1. `pool.submit(func, arg, arg_size)` 构建 Task
2. `task_ring_.try_push(task)` lock-free 入队
3. 无需通知 dispatch 线程（轮询）

### Worker 执行流程

1. Worker recv IpcMsg（非阻塞）
2. 读 func_ptr + data
3. 执行 func(arg)
4. send IpcMsg 结果回 Master

### 结果收集流程

1. epoll_wait 返回可读 worker fd
2. recv IpcMsg 获取 TaskResult
3. 存入 results_ map
4. 清理 worker busy 状态

### 优雅关闭

1. stop() 设置 running_ = false
2. eventfd 写入唤醒 master 线程
3. 遍历所有 worker 发送 MSG_QUIT
4. 等待 dispatch/master 线程 join
5. 依次 reap worker
6. 关闭 epoll/eventfd/signalfd
7. 销毁共享内存池

## IPC 协议

| 类型 | 方向 | 说明 |
|------|------|------|
| MSG_TASK | Master -> Worker | 单个任务（func_ptr + inline data） |
| MSG_BATCH | Master -> Worker | 批量任务 |
| MSG_RESULT | Worker -> Master | 任务结果 |
| MSG_QUIT | Master -> Worker | 通知退出 |

## 关键设计决策

| 设计点 | v1.0 | v2.0 |
|--------|------|------|
| 事件通知 | select | epoll |
| 任务队列 | mutex + queue | lock-free ring buffer |
| 信号处理 | signal handler | signalfd |
| 大参数 | socket 内联 | 共享内存 |
| CPU 绑定 | 无 | sched_setaffinity |
| 唤醒机制 | pipe | eventfd |
| 内存顺序 | 无 | C++ memory_order |
