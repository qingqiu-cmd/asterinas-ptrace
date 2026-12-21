# 工具链闭环：自研 tracer → strace 格式日志 → sctrace

## 目标

本实验验证一条从内核 ptrace 到用户态工具链的闭环：

```text
内核 ptrace
  → 自研 tracer 用 PTRACE_SYSCALL / GETREGS / PEEKDATA 读取系统调用
  → 输出 strace 兼容格式的日志
  → 仓库已有的 sctrace 按 SCML 做离线兼容性分析
```

它不替代 GDB 或 strace，也不是新的内核功能；目的在于证明：星绽已经实现的 ptrace ABI 可以被自研的用户态工具直接使用，并能与仓库已有的自动化分析工具衔接。

## 最小范围

- 只跟踪一个进程，不跟随 fork/clone；
- 只解析 `openat` 一个系统调用；
- 目标程序 `tracee_openat` 循环打开 `/etc/hosts`，不创建子进程；
- tracer 使用 `PTRACE_ATTACH`、`PTRACE_SETOPTIONS`、`PTRACE_SYSCALL`、`PTRACE_GETREGS`、`PTRACE_PEEKDATA` 和 `PTRACE_DETACH`；
- 不引入 SEIZE/INTERRUPT，不修改内核。

## 组成

### 1. 目标程序

`test/initramfs/src/regression/process/ptrace/tracee_openat.c`

在一个循环中执行：

```c
fd = syscall(SYS_openat, AT_FDCWD, "/etc/hosts", O_RDONLY, 0);
```

随后用 `read` 和 `close` 消费这个 fd，再短暂睡眠。它只使用单进程，不 fork，方便 tracer 只观察一个 tracee。

### 2. 自研 tracer

`test/initramfs/src/regression/process/ptrace/ptrace_tracer.c`

命令行：

```text
ptrace_tracer [-c count] [-o file] <pid>
```

追踪过程：

1. `PTRACE_ATTACH` 并等待初始 SIGSTOP；
2. 设置 `PTRACE_O_TRACESYSGOOD`；
3. 用 `PTRACE_SYSCALL` 在每个 syscall 入口和出口停止；
4. 用 `PTRACE_GETREGS` 读取寄存器，并结合入口/出口状态捕获 `openat` 的参数；
5. 用 `PTRACE_PEEKDATA` 读取路径字符串；
6. 在出口读取 `rax` 作为返回值，输出一行 strace 格式的日志；
7. 达到指定条数后 `PTRACE_DETACH`。

输出示例：

```text
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
```

### 3. sctrace 离线分析

把 guest 中的 `/tmp/tracer.log` 拷到宿主机后，在开发容器或宿主机运行：

```bash
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/tracer.log
```

`sctrace` 的解析器允许日志行省略 PID，因此单进程 tracer 的输出可以直接作为离线模式的输入。本实验使用开发容器中预装的 `sctrace`。

## 运行步骤

以下步骤使用带回归测试的 initramfs：

```bash
make kernel ENABLE_REGRESSION_TEST=true
make run_kernel ENABLE_REGRESSION_TEST=true
```

### Guest 内

```sh
cd /test/process/ptrace
./toolchain_demo.sh
```

`toolchain_demo.sh` 会启动 `tracee_openat`，运行 `ptrace_tracer -c 2`，并打印 `/tmp/tracer.log` 的内容。也可以手动执行：

```sh
./tracee_openat &
pid=$!
sleep 1
./ptrace_tracer -c 2 -o /tmp/tracer.log "$pid"
cat /tmp/tracer.log
kill "$pid"
```

### 宿主机

把 guest 的 `/tmp/tracer.log` 复制到宿主机，然后：

```bash
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/tracer.log
```

## 验证结果

guest 内实测输出：

```text
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
```

宿主机使用 `open_and_openat.scml` 运行 `sctrace`，返回码为 0；加 `--quiet` 时没有输出未匹配项。这说明日志能被 `sctrace` 解析，且所记录的 `openat` 与 SCML 规则匹配。

`ptrace_tracer` 与 `tracee_openat` 同时也在开发容器的 Linux 环境中验证过：tracer 输出的 `openat` 行与 guest 中的输出一致，`sctrace` 同样返回 0。

## 限制

- 只跟踪单进程，不跟随 fork/clone；
- 只解析 `openat` 的参数，其他 syscall 只用于维持入口/出口状态；
- 没有实现 SEIZE/INTERRUPT、信号传递、线程跟踪和 strace 的全部选项；
- 不是 strace 的替代品，也不用于宣称已实现完整的 ptrace 跟踪器。

## 后续可扩展方向

- 增加 `read`、`write`、`close` 的参数解析，并扩大 SCML 覆盖范围；
- 支持多线程/多进程跟踪（需要 clone 事件等内核能力）；
- 将 tracer 的 syscall 表与 `sctrace` 的 SCML 绑定，形成自动化回归测试。

当前版本的目标是证明闭环成立，并为后续扩展保留最小、可验证的基线。
