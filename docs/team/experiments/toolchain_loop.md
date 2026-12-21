# 工具链闭环：从自研 tracer 到 sctrace 的验证

## 1. 目标

本实验用于验证一条从内核 ptrace 接口到用户态分析工具的完整链路。其基本过程是：自研 tracer 借助内核提供的 `PTRACE_SYSCALL`、`PTRACE_GETREGS` 和 `PTRACE_PEEKDATA` 等请求读取目标进程的系统调用信息，将结果整理为 strace 兼容格式的日志，再交由仓库已有的 `sctrace` 按 SCML 规则进行离线分析。

```text
内核 ptrace
  → 自研 tracer 读取系统调用
  → 输出 strace 兼容格式的日志
  → sctrace 按 SCML 进行离线兼容性分析
```

这一实验不替代 GDB 或 strace，也不引入新的内核功能。它要说明的是：星绽已经实现的 ptrace ABI 不仅可以支撑现有调试工具，也可以被自研的用户态工具直接使用，并能够与仓库已有的自动化分析工具衔接。

## 2. 实现范围

为使链路保持可验证性，本实验对范围作了明确限制：

- 只跟踪一个进程，不跟随 fork 或 clone；
- 只解析 `openat` 一个系统调用；
- 目标程序 `tracee_openat` 循环打开 `/etc/hosts`，不创建子进程；
- tracer 使用 `PTRACE_ATTACH`、`PTRACE_SETOPTIONS`、`PTRACE_SYSCALL`、`PTRACE_GETREGS`、`PTRACE_PEEKDATA` 和 `PTRACE_DETACH`；
- 不引入 SEIZE、INTERRUPT 等范围外请求，也不修改内核代码。

## 3. 组成

### 1. 目标程序

目标程序位于 `test/initramfs/src/regression/process/ptrace/tracee_openat.c`。它在一个无限循环中执行：

```c
fd = syscall(SYS_openat, AT_FDCWD, "/etc/hosts", O_RDONLY, 0);
```

随后用 `read` 和 `close` 使用这个文件描述符，并短暂睡眠。该程序始终运行在单个进程中，不调用 fork，因此 tracer 只需要观察一个 tracee。

### 2. 自研 tracer

tracer 位于 `test/initramfs/src/regression/process/ptrace/ptrace_tracer.c`，命令行为：

```text
ptrace_tracer [-c count] [-o file] <pid>
```

其追踪过程如下：

1. 调用 `PTRACE_ATTACH`，并等待初始 SIGSTOP；
2. 设置 `PTRACE_O_TRACESYSGOOD`；
3. 用 `PTRACE_SYSCALL` 在每个系统调用的入口和出口停止；
4. 用 `PTRACE_GETREGS` 读取寄存器，并结合入口/出口状态捕获 `openat` 的参数；
5. 用 `PTRACE_PEEKDATA` 读取路径字符串；
6. 在出口读取 `rax` 作为返回值，输出一行 strace 格式的日志；
7. 达到指定条数后调用 `PTRACE_DETACH`。

输出示例如下：

```text
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
```

### 3. sctrace 离线分析

将 guest 中的 `/tmp/tracer.log` 复制到宿主机后，在开发容器或宿主机中运行：

```bash
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/tracer.log
```

`sctrace` 的解析器允许日志行省略 PID，因此单进程 tracer 的输出可以直接作为离线模式的输入。本实验使用开发容器中预装的 `sctrace`。

## 4. 运行步骤

以下步骤使用带回归测试的 initramfs：

```bash
make kernel ENABLE_REGRESSION_TEST=true
make run_kernel ENABLE_REGRESSION_TEST=true
```

### 1. guest 内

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

### 2. 宿主机

将 guest 的 `/tmp/tracer.log` 复制到宿主机，然后运行：

```bash
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/tracer.log
```

## 5. 验证结果

guest 内实测输出如下：

```text
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
```

宿主机使用 `open_and_openat.scml` 运行 `sctrace`，返回码为 0；加上 `--quiet` 时没有输出未匹配项。这说明日志能够被 `sctrace` 解析，且其中记录的 `openat` 与 SCML 规则匹配。

`ptrace_tracer` 与 `tracee_openat` 同时也在开发容器的 Linux 环境中验证过：tracer 输出的 `openat` 行与 guest 中的输出一致，`sctrace` 同样返回 0。

## 6. 限制

- 只跟踪单进程，不跟随 fork 或 clone；
- 只解析 `openat` 的参数，其他系统调用只用于维持入口/出口状态；
- 没有实现 SEIZE、INTERRUPT、信号传递、线程跟踪和 strace 的全部选项；
- 不是 strace 的替代品，也不用于宣称已经实现完整的 ptrace 跟踪器。

## 7. 后续可扩展方向

后续可以从以下方向扩展：

- 增加 `read`、`write`、`close` 的参数解析，并扩大 SCML 覆盖范围；
- 支持多线程、多进程跟踪，这需要 clone 事件等内核能力；
- 将 tracer 的系统调用表与 `sctrace` 的 SCML 绑定，形成自动化回归测试。

当前版本的目标是证明闭环成立，并为后续扩展保留一个最小、可验证的基线。
