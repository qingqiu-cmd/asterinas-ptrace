# P1 实验：ATTACH 的 SIGSTOP 长什么样

这个实验回答一个具体问题：

> Linux 的 `PTRACE_ATTACH` 给 tracee 发 `SIGSTOP` 后，
> tracer 用 `waitpid` + `PTRACE_GETSIGINFO` 到底看到什么？

## 怎么跑

在 dev 容器里（容器有 gcc）：

```bash
docker exec -it fervent_jennings bash
cd /root/asterinas/docs/team/experiments
gcc -g -O0 -o /tmp/attach_siginfo attach_siginfo.c
/tmp/attach_siginfo
```

## 实测结果（Linux 6.6，2026-11-28）

```
WIFSTOPPED=1 WSTOPSIG=19 (Stopped (signal))
si_signo=19 si_code=128 si_pid=0 si_uid=0
rip=0x7d16f41884d4 rsp=0x7ffe21bef6c8 rax=0xfffffffffffffdfe
child killed: WIFSIGNALED=1 WTERMSIG=9
```

关键：

- `WSTOPSIG = 19` = `SIGSTOP`
- `si_code = 128` = `SI_KERNEL`
- `si_pid = 0`、`si_uid = 0`（内核产生，不是某个用户进程）
- `PTRACE_KILL` 之后，子进程是 `WIFSIGNALED` + `WTERMSIG = 9`（SIGKILL）

## 为什么重要

星绽里发信号有两种：

| 类型 | `si_code` | 用在哪 |
|---|---|---|
| `KernelSignal` | `SI_KERNEL`（128） | 内核产生：ATTACH 的 SIGSTOP、EXITKILL 的 SIGKILL |
| `UserSignal` | `SI_USER` / `SI_TKILL` 等 | 用户 `kill()` / `tgkill()` |

所以 **ATTACH 应该用 `KernelSignal::new(SIGSTOP)`**，
不能用 `UserSignal::new_kill(SIGSTOP, ctx)`——后者会把 `si_pid` 设成 tracer 的 pid，
和 Linux 不一致。

代码锚点：

- `kernel/core/src/process/signal/signals/kernel.rs:22-24`
  （`KernelSignal::to_info()` 固定 `SI_KERNEL`）
- `kernel/core/src/process/posix_thread/ptrace/mod.rs:338`
  （`clear_tracees` 里用 `KernelSignal::new(SIGKILL)`，同一个模式）

## 在星绽上怎么验证

等 `attach_basic.c` 写好并接入回归后，在 guest 里跑：

```sh
/test/process/ptrace/attach_basic
```

期望和 Linux 一样：`WSTOPSIG=19`、`si_code=128`、`si_pid=0`、`si_uid=0`。
