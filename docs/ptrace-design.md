# 星绽 ptrace 设计文档

> 状态：**骨架（11/28）**，12/18 前填到 80%，12/22 定稿。
> 每个小节标了负责人；写完把 `TODO` 删掉。
> 相关：[现状审计](team/README.md) ｜ [接口契约](team/interfaces.md) ｜ [提交清单](competition/SUBMISSION.md)

| 小节 | 负责人 | 截止 |
|---|---|---|
| 1 背景 / 2 现状 | P1 | 12/05 |
| 3 总体设计 | P1 | 12/08 |
| 4 关键实现 | P1 + P2 | 12/15 |
| 5 安全论证 | P1 | 12/15 |
| 6 测试与对比 | P3 | 12/18 |
| 7 性能 | P3 | 12/18 |
| 8 创新点 | P1 + P3 | 12/18 |
| 9 局限 / 10 复现 | P1 + P3 | 12/20 |

---

## 1. 背景与问题

Linux 的调试器（GDB）、系统调用跟踪器（strace）都建立在 `ptrace(2)` 之上。
`ptrace` 允许一个进程（tracer）在得到内核许可后，暂停另一个进程（tracee）、
读写它的内存和寄存器、单步执行、在系统调用入口/出口停下来。

星绽（Asterinas）是一个用 Rust 写的、Linux ABI 兼容的 framekernel：
`ostd/` 是唯一允许 `unsafe` 的框架层，`kernel/` 必须是 safe Rust。
在这种约束下实现 ptrace，有两个值得研究的问题：

1. **语义**：ptrace 是一个多状态协议（attach / stop / wait / cont / detach），
   状态迁移和错误码必须与 Linux 一致，否则 GDB/strace 会用错。
2. **安全**：ptrace 是内核里少见的“用户指定地址 + 跨进程”访问。
   在 C 内核里这靠程序员小心；在 framekernel 里，它可以被 OSTD 的安全抽象
   （`VmIo` / `VmReader` / `VmWriter`）约束住。

本项目目标：在星绽上补齐 GDB/strace 所需的最小 ptrace 集合，
用回归测试、kselftest、与 Linux 的差分测试验证兼容性，
并给出 Rust/framekernel 下的安全论证与创新点。

---

## 2. 现状与基线审计

**代码位置**：

| 层 | 文件 |
|---|---|
| 请求分发 | `kernel/core/src/syscall/ptrace.rs` |
| 状态与 stop/resume | `kernel/core/src/process/posix_thread/ptrace/mod.rs` |
| options/event/wait 编码 | `kernel/core/src/process/posix_thread/ptrace/util.rs` |
| x86 ABI 映射 | `kernel/core/src/arch/x86/ptrace.rs` |

**已支持（基线）**：TRACEME、PEEK/POKE{TEXT,DATA,USER}、CONT、KILL、
SINGLESTEP、GETREGS/SETREGS、SYSCALL、SETOPTIONS、GETEVENTMSG、GETSIGINFO；
EXEC/EXIT 事件停、`PTRACE_O_EXITKILL`、`TracerPid`、wait 侧 ptrace-stop 编码。

**缺口**：ATTACH、DETACH、GETREGSET/SETREGSET、SEIZE/INTERRUPT/LISTEN、
GETSIGMASK/SETSIGMASK、GET_SYSCALL_INFO、FPU 寄存器、硬件观察点（DR）、
clone 家族事件停。

**权限模型**：`PosixThread::check_alien_access_from` →
capability LSM（uid/gid 或 `CAP_SYS_PTRACE`）→ Yama（scope 0/1/2/3）。

> 详细审计见 [docs/team/README.md](team/README.md) 与
> [docs/team/interfaces.md](team/interfaces.md)。

---

## 3. 总体设计

> TODO(P1, 12/08)：补一张分层图（mermaid）+ 一张状态机图 + 一张权限矩阵。

要写清楚：

- **分层**：用户态工具 → `sys_ptrace` 分发 → 状态层（`TraceeStatus`）→
  ABI 层（`arch/x86/ptrace.rs`）→ OSTD（`UserContext` / `VmIo`）。
- **状态机**：未附着 / 已附着运行 / ptrace-stop（信号停 / 事件停 / syscall 停）/
  已分离。每条边的合法条件、错误码。
- **权限**：谁能调试谁（父→子、同 uid 非祖先、root、scope=3）。
- **锁顺序**：`tracer.tracees` → `tracee.tracee_status`。

---

## 4. 关键实现

> TODO(P1+P2, 12/15)：每节 1 张图 + 关键代码片段（≤20 行）+ 错误码表。

### 4.1 ATTACH（P1-1）

#### 目标与状态迁移

```
idle --ATTACH--> attached --SIGSTOP + wait--> stopped
```

ATTACH 只负责“建立关系 + 发送 SIGSTOP”，**不等待** tracee 停下。
真正的 stop 发生在信号投递路径里的 `ptrace_stop`，tracer 用 `wait` 读取。

#### 调用链

```
用户：ptrace(PTRACE_ATTACH, tid, 0, 0)
  → sys_ptrace（syscall/ptrace.rs:21）
    → PTRACE_ATTACH 分支
      → pid_table::pid_table_mut().get_thread(tid)   （pid_table.rs:117）
      → tracee_thread.is_exited()
      → do_ptrace_attach（syscall/ptrace.rs:148）
          → 主线程检查
          → 同进程拒绝
          → check_alien_access_from（capability + Yama）
          → attach_to（ptrace/mod.rs:267）→ set_tracer（:360）
      → enqueue_signal(KernelSignal::new(SIGSTOP))   （posix_thread/mod.rs:262）
  → 信号投递 → ptrace_stop（ptrace/mod.rs:389）→ do_ptrace_stop（:471）
tracer：waitpid → wait_ptrace_stopped（ptrace/mod.rs:126 / wait.rs:243）
```

#### 为什么顺序是“先登记、再发信号”

如果先发 `SIGSTOP`：

1. tracee 可能先停在 `do_ptrace_stop`，但 tracer 的 `tracees` 表里还没有它；
2. `do_ptrace_stop` 需要 `state.tracer()` 才知道通知谁，此时是 `None`，
   stop 会走 `NotTraced` 分支而没有被记录；
3. tracer 的 `wait` 找不到这个 tracee，返回 `ECHILD`/`ESRCH`。

所以顺序固定为：**权限 + 插表 → 发 SIGSTOP**。

#### 信号选择：实测 Linux 的 `si_code`

在 WSL2 6.6 上写 C 程序实测：

```
status=0x137f sig=19 si_code=128 si_pid=0 si_uid=0
```

- `si_code = 128` 是 **`SI_KERNEL`**；
- `si_pid = 0`、`si_uid = 0`。

星绽的 `KernelSignal::to_info()` 正好是 `siginfo_t::new(num, SI_KERNEL)`，
因此 ATTACH 用 `KernelSignal::new(SIGSTOP)`；用 `UserSignal` 会得到 `SI_USER`，不兼容。

#### 错误码

| 情况 | errno | 返回点 |
|---|---|---|
| `tid` 不存在 | `ESRCH` | `get_thread(...).ok_or_else(...)` |
| 目标已经退出 | `ESRCH` | `is_exited()` 检查 |
| 自己抓自己 / 同进程 | `EPERM` | `do_ptrace_attach` |
| 已经有人 trace | `EPERM` | `set_tracer` |
| uid / Yama 权限不够 | `EPERM` | `check_alien_access_from` |
| tracer 不是主线程 | `EOPNOTSUPP` | `do_ptrace_attach`（当前限制） |

#### 测试设计：`attach_basic.c`

| 步骤 | 作用 |
|---|---|
| 子进程 `for (;;) pause();` | 让 ATTACH 的目标是**运行中的线程**，而不是已经停住的 |
| 父进程 `sleep(1)` | 给子进程时间跑起来 |
| `PTRACE_ATTACH` | 建立关系 + 发 SIGSTOP；返回时 tracee 不一定已经停 |
| `waitpid` | 等“停住了”的通知，断言 `WIFSTOPPED && SIGSTOP` |
| `PTRACE_GETREGS` | 证明处于 ptrace-stop 且有寄存器快照；断言 `rip != 0` |
| `kill(SIGKILL)` | 还没有 DETACH，先杀掉收场 |
| `SKIP_TEST_IF(NoAttach)` | Yama scope=3 时直接跳过 |

#### 实现记录（真实踩坑）

1. **`Error::ESRCH` vs `Errno::ESRCH`**：`Error` 是错误对象，`Errno` 才是错误码；
   第一次写成了 `Error::ESRCH`，编译器直接报类型不匹配。
2. **漏了 `pid_table` import**：调用了 `pid_table::pid_table_mut()` 但 `use` 里没有它，
   编译器报 unresolved module。
3. **`parse_metadata!` 的 “cannot get metadata”**：
   `component::parse_metadata!()` 在编译 `aster-core` 时会 shell 出
   `cargo metadata`；那次网络抖动导致嵌套命令超时，proc macro panic。
   手动在容器里跑 `cargo metadata` 返回 rc=0，说明不是代码问题；
   重试 / `CARGO_NET_OFFLINE=true` 可绕过。
4. **`VDSO_LIBRARY_DIR` 红叉**：IDE 在宿主机运行，没有容器里的
   `VDSO_LIBRARY_DIR=/root/linux_vdso`；这是编辑器环境问题，不是代码问题。
5. **`wait` 不等于“让 tracee 停”**：停是 `SIGSTOP` + `ptrace_stop` 造成的，
   `wait` 只是读取已经发生的 stop。

#### 局限

- 还没有 DETACH（P1-2）；
- tracer 必须是主线程（当前 `EOPNOTSUPP` 限制）；
- `get_thread` 与 `is_exited` 之间仍有极小 race；
- `PTRACE_KILL` 目前没有检查“必须处于 stop”（既有行为，P1-4 再评估）。

### 4.2 GETREGSET / SETREGSET

- `NT_PRSTATUS` = 216 字节（复用 `CUserRegsStruct`）；
- `iovec` 的 `iov_len` 语义（实验表：0 / 100 / 216 / 4096）；
- `NT_X86_XSTATE`（如 GDB 需要）；
- 安全：用户 `iov_len` 不可信，固定上限。

### 4.3 SYSCALL 停

- `task.rs` 在 `handle_syscall` 前后各停一次；
- `orig_rax` 在入口/出口的语义；
- `PTRACE_O_TRACESYSGOOD` 下的 `SIGTRAP|0x80`。

### 4.4 安全门

- capability + Yama 的调用链；
- 负向测试：非祖先 / 重复 attach / attach 自己 / scope=3。

---

## 5. Rust / OSTD 安全论证

> TODO(P1, 12/15)。

要点：

1. `kernel/` 里 **零 `unsafe`**（用 `grep` 证明）；
2. 跨进程内存访问全部走 `VmIo`（`read_alien` / `write_alien`），
   地址由 OSTD 检查，不产生裸指针；
3. TCB 不变：没有为了 ptrace 往 OSTD 加新 `unsafe`（若加 DR 支持则例外，要单独论证）；
4. 用户输入（`addr` / `data` / `iov_len`）全部校验，错误返回 `EIO`/`EINVAL`，
   不允许 panic；
5. 负向 fuzz：随机地址/长度只返回错误，不 panic。

---

## 6. 测试与一致性（含对比分析）

> TODO(P3, 12/18)。

### 6.1 回归测试

- 基线 24 个 ptrace 用例（x86_64）；
- 新增：ATTACH/DETACH、GETREGSET/SETREGSET、安全负向；
- 命令：`make run_kernel AUTO_TEST=regression`，看 `qemu.log`。

### 6.2 kselftest

- `x86:ptrace_syscall_64` 从 blocklist 移除并通过（或记录部分通过原因）；
- 命令：`CONFORMANCE_TEST_SELECTOR=x86:ptrace_syscall_64 make run_kernel AUTO_TEST=conformance CONFORMANCE_TEST_SUITE=kselftest`。

### 6.3 与 Linux 的差分

同一段 C 程序在 Linux 和星绽各跑一遍，比较
`{request, ret, errno, wait status}`；差异分三类：真 bug / 已知差异 / 语义取舍。

### 6.4 与类似项目对比

| 项目 | ptrace 覆盖 | 内存安全 | 权限模型 | 与本项目差异 |
|---|---|---|---|---|
| **Linux 6.x** | 完整 | C，unsafe | capability + Yama | 语义基线；我们只覆盖 GDB/strace 所需子集 |
| **gVisor** | 部分（用户态内核） | Go | 自有 | 其 ptrace 测试可作为 ABI 参考 |
| **星绽 0.19.0 基线** | 16 个 request | Rust safe kernel | capability + Yama | 缺 ATTACH/GETREGSET 等 |
| **本项目** | 目标：GDB/strace 最小集 | 同上 + 类型安全用户态库 | 复用 + 负向测试 | 见第 8 节 |

> 对比数据要附来源（man page / 源码链接 / 测试输出），不要只写结论。

---

## 7. 性能

> TODO(P3, 12/18)。至少 3 个指标，每个写清方法、样本数、环境。

| 指标 | 方法 | 星绽 | Linux | 说明 |
|---|---|---|---|---|
| attach 延迟 | `clock_gettime` 前后差，100 次取中位数 | TODO | TODO | 受调度影响，注明环境 |
| stop→cont 往返 | tracee `raise(SIGSTOP)` 后 `waitpid` + `CONT` | TODO | TODO | |
| 每次 syscall 跟踪开销 | `PTRACE_SYSCALL` 跟踪 N 次 `getppid` | TODO | TODO | |

> 结论要写“在什么环境下、测了多少次、方差多大”，不要只给一个数。

---

## 8. 创新点（claim → mechanism → evidence）

> TODO(P1+P3, 12/18)。最多 2 个主打 + 1 个可选，不要摊大饼。

### 8.1 类型状态化的调试会话（A-lite）

- **主张**：把 attach/detach 协议编码进 Rust 类型，让“detach 后误用”在编译期不可表达。
- **机制**：用户态 `ptrace-rs` 的 `DebugSession<Attached>`；`detach(self)` 消耗 self；
  内核侧在 stop/resume/detach 加状态不变量断言。
- **证据**：`trybuild` 编译失败负例 + 迁移测试 + 状态图。
- **局限**：内核侧不重写结构，只加断言。

### 8.2 与 Linux 的差分一致性（C）

- **主张**：同一份 C 测试在 Linux 与星绽上跑，逐项 diff，差异可归类。
- **机制**：规范化输出 `DIFF|request|ret|errno|status`。
- **证据**：一致性矩阵 + 差异说明。

### 8.3 工具链闭环（F-lite，可选）

- **主张**：我们自己的 tracer 输出 strace 兼容格式，喂给仓库已有的 `sctrace`，
  形成“内核 ptrace → tracer → 兼容性判定”的闭环。
- **机制**：`sctrace <scml> --input trace.log`。
- **证据**：Demo + 与 strace 输出对比。

---

## 9. 局限与未来工作

> TODO(P1, 12/20)。

- 未实现：LISTEN、SYSEMU、GETFPXREGS、clone 家族事件、硬件观察点（DR）；
- 未实现/部分：完整 `NT_X86_XSTATE`；
- 不支持 32 位用户态；
- 性能数据只在 QEMU + KVM 下测，未覆盖物理机；
- 未来：把 `is_stopped` 与 `TraceeState` 合并成单一状态枚举；
  给 OSTD 加 DR 保存/恢复，支持硬件观察点。

---

## 10. 复现步骤

> TODO(P3, 12/20)：在干净机器上从头跑一遍，确保命令可复制。

```bash
# 1. 进开发容器
docker run -it --privileged --network=host -v /dev:/dev \
  -v $(pwd):/root/asterinas \
  asterinas/dev:0.19.0-20261012

# 2. 构建
cd /root/asterinas
make kernel

# 3. 回归
make run_kernel AUTO_TEST=regression
# 期望：All regression tests passed.

# 4. GDB demo（guest 内）
# 见 docs/competition/DEMO_SCRIPT.md

# 5. strace / sctrace demo
# 见 docs/competition/DEMO_SCRIPT.md
```
