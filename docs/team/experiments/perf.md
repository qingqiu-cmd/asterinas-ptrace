# P2 ptrace 性能实验

## 环境
### Linux 对照组
- 环境：Docker 容器（osdk-dev 镜像），宿主机 WSL2 内核
- uname -a: Linux pp 6.18.58.1-microsoft-standard-WSL2 #1 SMP PREEMPT_DYNAMIC Tue Oct 27 00:24:11 UTC 2026 x86_64 x86_64 x86_64 GNU/Linux
- CPU: 13th Gen Intel(R) Core(TM) i9-13980HX, 32 CPUs, x86_64
- yama ptrace_scope: 1
- 样本数：attach N=100，roundtrip N=500，syscall N=2000；每个指标连续跑 3 次取中位数

### Asterinas (QEMU)
- QEMU 启动参数：make run_kernel ENABLE_REGRESSION_TEST=true
- CPU：QEMU x86_64 guest
- 样本数：attach N=10，roundtrip N=50，syscall N=200（QEMU 模拟开销大，样本数下调；记录 1 次运行）
- 运行命令：guest 内 /test/process/ptrace/perf_bench 10 50 200

## 方法
- 计时：clock_gettime(CLOCK_MONOTONIC)
- 指标 1：attach 一次 = fork 子进程并等待运行后，计时 ptrace(PTRACE_ATTACH) + waitpid，再 kill 清理
- 指标 2：stop/resume 往返 = 子进程循环 raise(SIGSTOP)，父进程 PTRACE_CONT + waitpid 计时
- 指标 3：PTRACE_SYSCALL 额外开销 = 子进程循环 N 次 syscall(SYS_getpid)；对比无 tracer 基线总时间与 PTRACE_SYSCALL 跟踪总时间（每次 syscall 有 entry+exit 两次 stop）

## 汇总结果
| 指标 | Linux 中位数 (ns) | Asterinas QEMU (ns) | 备注 |
|---|---:|---:|---|
| attach 一次（attach+wait） | 22515.7 | 46590.5 | Linux N=100；Asterinas N=10 |
| stop/resume 往返 | 29992.8 | 24925.1 | Linux N=500；Asterinas N=50 |
| PTRACE_SYSCALL 每次 syscall 额外开销 | 57538.7 | 41420.1 | Linux N=2000；Asterinas N=200 |
| （参考）每次 ptrace stop 额外开销 | 28762.1 | 20658.4 | 每次 syscall 2 次 stop |

## 波动区间

Linux 对照组每个指标运行 3 次，结果如下：

| 指标 | 最小值 | 中位数 | 最大值 |
|---|---:|---:|---:|
| attach 一次（attach+wait） | 20.4 µs | 22.5 µs | 24.1 µs |
| stop/resume 往返 | 29.7 µs | 30.0 µs | 32.4 µs |
| `PTRACE_SYSCALL` 每次 syscall 额外开销 | 55.8 µs | 57.5 µs | 60.3 µs |

Asterinas QEMU 只做了两次单次采样（12/20 与 12/21），两次结果如下：

| 指标 | 12/20 | 12/21 | 两次范围 |
|---|---:|---:|---:|
| attach 一次（attach+wait） | 46.6 µs | 74.2 µs | 46.6–74.2 µs |
| stop/resume 往返 | 24.9 µs | 63.6 µs | 24.9–63.6 µs |
| `PTRACE_SYSCALL` 每次 syscall 额外开销 | 41.4 µs | 88.9 µs | 41.4–88.9 µs |

QEMU 的两次结果差异较大，且样本量小、只运行单次，因此只能用于说明数量级和波动，不用于严格性能比较。


## 原始输出
### Linux
```text
PERF_ATTACH n=100 attach_syscall_avg_ns=17850.8 wait_avg_ns=2553.0 attach_plus_wait_avg_ns=20403.8
PERF_ROUNDTRIP n=500 avg_ns=29680.7
PERF_SYSCALL n=2000 baseline_total_ns=147046 traced_total_ns=111666985 stops=4001 extra_total_ns=111519939 extra_per_syscall_ns=55760.0 extra_per_stop_ns=27873.0
PERF_ATTACH n=100 attach_syscall_avg_ns=19938.6 wait_avg_ns=4158.8 attach_plus_wait_avg_ns=24097.3
PERF_ROUNDTRIP n=500 avg_ns=32433.2
PERF_SYSCALL n=2000 baseline_total_ns=148307 traced_total_ns=115225610 stops=4001 extra_total_ns=115077303 extra_per_syscall_ns=57538.7 extra_per_stop_ns=28762.1
PERF_ATTACH n=100 attach_syscall_avg_ns=18992.2 wait_avg_ns=3523.5 attach_plus_wait_avg_ns=22515.7
PERF_ROUNDTRIP n=500 avg_ns=29992.8
PERF_SYSCALL n=2000 baseline_total_ns=379877 traced_total_ns=121079531 stops=4001 extra_total_ns=120699654 extra_per_syscall_ns=60349.8 extra_per_stop_ns=30167.4

## 12/21 QEMU 复核

复核命令与 12/20 相同：

```text
/test/process/ptrace/perf_bench 10 50 200
```

本次输出：

```text
PERF_ATTACH n=10 attach_syscall_avg_ns=19812.9 wait_avg_ns=54402.5 attach_plus_wait_avg_ns=74215.4
PERF_ROUNDTRIP n=50 avg_ns=63553.0
PERF_SYSCALL n=200 baseline_total_ns=1213202 traced_total_ns=18998879 stops=401 extra_total_ns=17785677 extra_per_syscall_ns=88928.4 extra_per_stop_ns=44353.3
```

与 12/20 的 QEMU 单次结果（46.6 / 24.9 / 41.4 µs）相比差异明显。QEMU 样本较小且只跑一次，性能数据应视为数量级参考，不作为严格结论。
