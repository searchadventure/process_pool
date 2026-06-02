# Process Pool 路线图

## v2.0.0 (当前)

- [x] epoll 事件驱动替代 select
- [x] signalfd 信号同步集成
- [x] lock-free RingBuffer 任务队列
- [x] ShmPool 共享内存池大参数零拷贝
- [x] CPU 亲和性 sched_setaffinity
- [x] eventfd 高效唤醒
- [x] sendmsg/recvmsg iovec 批量 IO
- [x] SOCK_NONBLOCK/SOCK_CLOEXEC 原子创建
- [x] C++17 memory_order 精确内存序
- [x] 毫秒级日志时间戳
- [x] 批量任务 MSG_BATCH 协议预留
- [x] Worker 任务计数器最小负载调度
- [x] 性能基准测试套件

## v2.1.0

- [ ] io_uring 替代 epoll+sendmsg 零拷贝 IO
- [ ] NUMA 感知内存分配 mbind/move_pages
- [ ] 共享内存环形结果通道 消除 socketpair 结果拷贝
- [ ] 任务优先级队列 TaskPriority 抢占调度
- [ ] 动态扩缩容 队列深度自动调整 Worker
- [ ] 任务超时强制终止 SIGALRM + timerfd
- [ ] 热升级 共享内存传递 fd 无缝重启 Worker

## v2.2.0

- [ ] 分布式进程池 etcd/ZooKeeper 服务发现
- [ ] TCP Worker 跨主机任务分发
- [ ] mTLS 加密信道
- [ ] Protobuf 序列化替换 IpcMsg 裸结构体
- [ ] 管理 API gRPC/HTTP 控制面
- [ ] Prometheus metrics 暴露
- [ ] seccomp/cgroup 沙箱 Worker

## v3.0.0

- [ ] eBPF 可观测性
- [ ] DPU/SmartNIC offload
- [ ] 异构 Worker CPU/GPU/NPU 混合调度
- [ ] 多 Master 高可用 Raft 共识
