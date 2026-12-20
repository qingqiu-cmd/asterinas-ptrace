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

### 3.1 分层

```mermaid
flowchart TD
    USER["用户态工具（GDB / strace / ptrace-rs）"] --> DISPATCH["sys_ptrace（syscall/ptrace.rs）"]
    DISPATCH --> STATE["状态层（TraceeStatus / TraceeState）"]
    STATE --> ABI["x86 ABI（arch/x86/ptrace.rs）"]
    STATE --> PERM["权限门（capability / Yama）"]
    STATE --> STOP["停止/唤醒（task.rs、do_ptrace_stop）"]
    STATE --> MEM["tracee 内存（VmIo）"]
    ABI --> OSTD["OSTD（UserContext / FpuContext / VmIo）"]
    STOP --> OSTD
    MEM --> OSTD
```

| 层 | 位置 | 作用 |
|---|---|---|
| 请求分发 | `syscall/ptrace.rs:26` | 解析 `request/tid/addr/data`，按 `PtraceRequest` 分发 |
| 状态层 | `ptrace/mod.rs:451` 的 `TraceeStatus`、`:1000` 的 `TraceeState` | tracer 关系、stop 状态、账本、运行/停止切换 |
| x86 ABI | `arch/x86/ptrace.rs:27` 的 `CUserRegsStruct`、`:62` 的 `from_regs`、`:98` 的 `apply_to` | `user_regs_struct` 与 `UserContext` 互转 |
| 停止路径 | `thread/task.rs:83`、`ptrace/mod.rs:616` 的 `do_ptrace_stop` | 停在哪里、怎么等唤醒、怎么恢复现场 |
| 权限 | `process/posix_thread/alien_access.rs:15`、`security/lsm/modules/capability.rs:28`、`yama.rs:42` | capability、Yama scope |
| 内存 | `vm/vmar/vmar_impls/access_alien.rs:30/55`、`ostd/src/mm/io/mod.rs:70` | 跨进程读写，不碰裸指针 |

### 3.2 状态机

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Attached: ATTACH 过权限门，登记 tracees，发 SIGSTOP
    Attached --> Stopped: SIGSTOP / 事件 / syscall 进入 do_ptrace_stop
    Attached --> Detached: tracer 退出 / clear_tracees
    Attached --> Exited: tracee 退出
    Stopped --> Attached: CONT / SYSCALL / SINGLESTEP
    Stopped --> Detached: DETACH（必须停着）
    Stopped --> Exited: SIGKILL 打断或 tracee 退出
    Detached --> [*]
    Exited --> [*]
```

状态和字段（`ptrace/mod.rs:451` / `:1000`）：

- **Idle**：`tracee_status` 还没建立（`Once`），没有 tracer。
- **Attached**：`tracer` 是 `Some`、`is_stopped=false`；tracee 可以跑。
- **Stopped**：`is_stopped=true`；`TraceeState.signal` 记录这次 stop 的信号，`event` 记录事件停，`user_context` 等保存现场。
- **Detached**：`tracer` 清空、`tracees` 表删除、tracee 被唤醒。
- **Exited**：tracee 退出，tracer 侧清理 `tracees`。

几条边上的条件和错误码：

- `Idle → Attached`：`ATTACH` 先过 `pid_table` 查找、主线程检查、同进程检查、`check_alien_access_from`（capability/Yama）、`set_tracer`（已有人 trace → EPERM）；不满足分别返回 `ESRCH/EOPNOTSUPP/EPERM`（§4.5）。
- `Attached → Stopped` 不是由 `wait` 触发的：停是 `SIGSTOP`/事件/syscall 进入信号投递路径后由 `do_ptrace_stop` 做的；`wait` 只是读已经发生的 stop（`ptrace/mod.rs:127`）。
- `Stopped → Attached`：`CONT/SYSCALL/SINGLESTEP`（`resume`，`ptrace/mod.rs:805`）；不处于 stop 时发这些请求返回 `ESRCH`（`check_ptrace_stopped`）。
- `Stopped → Detached`：`PTRACE_DETACH`（`ptrace/mod.rs:159`）；没停着返回 `ESRCH`；带信号则注入、不带则清账本（§4.2）。
- 任何停止都可能被 `SIGKILL` 打断（`do_ptrace_stop` 的 `Interrupted` 分支）：会把现场和 FPU 快照清掉，tracee 直接结束。
- 不是所有 stop 都来自信号：`PTRACE_O_TRACEFORK` 等会让 `do_ptrace_stop` 记一个 `event`（`TraceeState.event`）；`PTRACE_SYSCALL` 的停由 `is_tracing_syscall` 打开（§4.4）。

锁顺序固定为 **`tracer.tracees` → `tracee.tracee_status`**（`ptrace/mod.rs:336`、`:400`、`:427` 都有注释；`wait` 也只读状态，遵守同一顺序）。

### 3.3 权限矩阵

先过公共门（都在 `do_ptrace_attach`，详见 §4.5）：

- `tid` 不存在 / 已退出 → `ESRCH`；
- tracer 不是主线程 → `EOPNOTSUPP`；
- tracer 和 tracee 在同一进程（含 attach 自己）→ `EPERM`；
- 已经有人 trace → `set_tracer` 返回 `EPERM`。

公共门之后只剩 capability 和 Yama（`check_alien_access_from`，`alien_access.rs:15`）：

| tracer 情形 | capability（同 uid/gid 或 `CAP_SYS_PTRACE`） | Yama scope 0 | scope 1 | scope 2 | scope 3 |
|---|---|---|---|---|---|
| 同 uid/gid、祖先（无 CAP） | 通过 | ✅ | ✅ | ❌ | ❌ |
| 同 uid/gid、非祖先（无 CAP） | 通过 | ✅ | ❌ | ❌ | ❌ |
| 不同 uid/gid（无 CAP） | ❌ | ❌ | ❌ | ❌ | ❌ |
| 有 `CAP_SYS_PTRACE`（root） | 通过 | ✅ | ✅ | ✅ | ❌ |
| 自己 / 同一进程 | 公共门直接拒绝 | ❌ | ❌ | ❌ | ❌ |

- capability 里的“同 uid/gid”要求 real/effective/saved 三组 uid 和 gid 都一致（`security/lsm/modules/capability.rs:59-64`）。
- scope 0 `Disabled` / 1 `Relational` / 2 `Capability` / 3 `NoAttach` 的判定在 `security/lsm/modules/yama.rs:42-56`；scope 3 即使有 CAP 也拒绝（`:55`）。
- 其余请求（DETACH/GETREGS/…）不再走 capability/Yama：`get_tracee` 查不到 → `ESRCH`；查得到说明 tracer 已经拥有这个 tracee（“表就是权限”）。
- 测试覆盖：`negative.c` 的 24/24 与 `nonancestor` 的 7/7 见 §4.5；`scope=3` 不可逆，测试只做跳过、不主动设置。

---

## 4. 关键实现

> TODO(P1+P2, 12/15)：每节 1 张图 + 关键代码片段（≤20 行）+ 错误码表。
> 行号以当前 `main` 为准（代码会重构，优先看函数名/文件名）。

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
      → do_ptrace_attach（syscall/ptrace.rs:176）
          → 主线程检查
          → 同进程拒绝
          → check_alien_access_from（capability + Yama）
          → attach_to（ptrace/mod.rs:298）→ set_tracer（:428）
      → enqueue_signal(KernelSignal::new(SIGSTOP))   （posix_thread/mod.rs:262）
  → 信号投递 → ptrace_stop（ptrace/mod.rs:75）→ do_ptrace_stop（:571）
tracer：waitpid → wait_ptrace_stopped（ptrace/mod.rs:127 / wait.rs:243）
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

- tracer 必须是主线程（当前 `EOPNOTSUPP` 限制）；
- `get_thread` 与 `is_exited` 之间仍有极小 race；
- `PTRACE_KILL` 目前没有检查“必须处于 stop”（既有行为，P1-4 再评估）。

### 4.2 DETACH（P1-2）

#### 目标与状态迁移

```
stopped --DETACH(sig=0)----> running            （丢弃这次 stop 的信号）
stopped --DETACH(sig!=0)--> running + 投递 sig
running / 不是本 tracer 的 tracee / 已退出 --DETACH--> ESRCH（关系不变）
```

DETACH 是唯一一个“拆掉关系还让 tracee 继续跑”的请求，它同时改四处：
点名册（`tracees`）、白板（`TraceeState`）、灯（`is_stopped`）、以及 tracee 的挂起状态（唤醒）。
拆完必须满足：`is_stopped == false`、`state.tracer == None`、tid 不在 `tracees` 里、
`options/event` 回到默认。

#### 调用链

```
用户：ptrace(PTRACE_DETACH, tid, 0, sig)
  → sys_ptrace 的 PTRACE_DETACH 分支（syscall/ptrace.rs:66）
    → parse_ptrace_injected_signal(data)             （EINVAL）
    → ctx.posix_thread.detach_tracee(tid, sig, ctx)  （ptrace/mod.rs:352）
        → tracees.lock()                             （锁顺序：tracees → state）
        → tracees.get(&tid)                          （ESRCH）
        → tracee.ptrace_detach(sig, ctx)             （:159）
            → detach_tracer_stopped_with             （:453）
                → check_ptrace_stopped               （ESRCH）
                → detach_locked                      （:467）
                    断 tracer / 关单步 / 清 syscall 标记
                    改账本（sig 非 0 则 inject，否则 clear）
                    options = empty，event = None
                    is_stopped = false
            → wake_signalled_waker()                 （state 锁外）
        → tracees.remove(&tid)
```

#### 为什么 wake 在 state 锁外、tracees 锁内

- **必须在 state 锁外**：被唤醒的 tracee 醒来第一件事就是拿 `state` 锁
  （`do_ptrace_stop` 的收尾，`:632`），锁内 wake 会让它当场阻塞。
- **可以在 tracees 锁内**：waker 路径不碰 `tracees`，且与既有的
  `cleanup_exited_tracee`（`wait.rs:251-260`）模式一致，不会造成锁序反转。

#### 信号语义：账本而不是邮筒

| 进入时账本 | `sig = 0` | `sig != 0` |
|---|---|---|
| `Pending`（没 wait 过） | `clear()` 丢弃 | `inject()` 覆盖 |
| `Consumed`（wait 过） | `clear()` 丢弃 | `inject()` 覆盖 |

`clear()` 只处理账本上**那一个** stop 信号，线程邮筒（`sig_queues`）里的信号不受影响。
tracee 被唤醒后，`do_ptrace_stop` 尾部再 `clear()` 一次：拿到 `Injected` 的信号就交给
`signal/mod.rs:89-124` 投递，拿到 `None` 就直接回用户态。

#### 错误码

| 情况 | errno | 返回点 |
|---|---|---|
| 本线程不是 tracer（没有表） | `ESRCH` | `tracees()` 返回 `None` |
| tid 不在表里（含重复 detach） | `ESRCH` | `tracees.get(&tid)` |
| tracee 没停 | `ESRCH` | `check_ptrace_stopped` |
| `data` 不是合法信号号 | `EINVAL` | `parse_ptrace_injected_signal` |
| 成功 | `0` | `sys_ptrace` 统一返回 |

#### 测试设计：`detach_basic.c`

| 用例 | 断言 | 为什么这样测 |
|---|---|---|
| 正向 `DETACH(0)` | 子进程读 pipe 后回写一个字节；`GETREGS` 返回 `ESRCH`；子进程正常退出 | 只看 `waitpid(WNOHANG) == 0` 区分不了“在跑”和“永远卡在 ptrace-stop” |
| 带信号 `DETACH(SIGUSR1)` | handler 写回的字节可读；随后 `waitpid(WNOHANG) == 0` | 证明注入送达，且原 SIGSTOP 没有被补送 |
| 跑着时 `DETACH` | `ESRCH`，且表里仍保留该 tid | `CONT` 同步清 `is_stopped`，不依赖调度 |
| 重复 `DETACH` | 第二次 `ESRCH` | 证明摘表成功 |

12/08 容器验证：`detach_basic` **35/35**，`attach_basic` 仍 **7/7**（`make run_kernel
ENABLE_REGRESSION_TEST=true`，guest `/test/process`）。

#### 实现中的四个坑

1. 回调 `FnOnce(&TraceeState)` 的不可变借用让 `inject` 编译不过 → 改成 `&mut`
   （两个调用点都只读，不受影响）。
2. `check_ptrace_stopped` 需要 `MutexGuard`，不能“先单独检查、再调 detach”（TOCTOU）
   → 新增 `detach_tracer_stopped_with`，检查与复位在同一把锁里。
3. `options` 必须在回调**之后**复位：`clear_tracees` 的回调要读 `PTRACE_O_EXITKILL`
   （`:392-401`），先清就判不到了。
4. 不能用 `enqueue_signal` 代替 `inject`：`StopByPtrace` 只被 SIGKILL 打断
   （`signal/pause.rs:151-153`），而且账本上的 SIGSTOP 会被补送，tracee 会再停一次。

#### 局限

- tracer 仍必须是主线程（与 ATTACH 相同）；
- 没 `wait` 过就直接 DETACH 时，未读的 stop 信号被丢弃；这是否与 Linux 完全一致
  **尚未实测**（沙盒按“丢弃”建模），P1-4 补实验；
- `options/event` 的复位对所有 detach 路径生效（tracer 退出、tracee 退出清理）；
  与 Linux `ptrace_unlink` 清 ptrace flags 的行为对齐，但本仓库未逐行核对；
- 未处理 group-stop / `SEIZE` 场景（P1-5）。

### 4.3 GETREGSET / SETREGSET（P2-1 / P2-2）

#### 目标

用“带标签的盒子”读写 tracee 的寄存器：`addr` 是标签（regset id），
`data` 指向一个 `struct iovec`（`iov_base` 是缓冲区，`iov_len` 是长度）。

当前 main 实现：x86-64 的 `NT_PRSTATUS`（通用寄存器，216 字节）
和两个 FPU 盒子 `NT_FPREGSET` / `NT_X86_XSTATE`。

#### Linux ABI：iov_len 的真实规则（WSL2 6.6.87.2 实测）

| iov_len | GETREGSET | 写回的 iov_len | SETREGSET |
|---|---|---|---|
| 0 | 成功，什么都不写 | 0 | 成功，什么都不改 |
| 8 / 16 | 成功，按长度拷 | 原值 | 成功，只改对应字 |
| 100 | **EINVAL**（不是 8 的倍数） | 100 | **EINVAL** |
| 104 / 200 | 成功，按长度拷 | 原值 | 成功 |
| 215 / 217 | **EINVAL** | 原值 | **EINVAL** |
| 216 | 成功 | 216 | 成功（值合法时） |
| 4096 / 4200 | 成功，只拷 216 | 216 | 成功，只取 216 |

补充：

- `iov_base = NULL` + `iov_len = 216` → `EFAULT`；`iov_len = 0` 时 NULL 也成功。
- SETREGSET 传入非法寄存器值（如 `cs`/`ss` 为 0）→ `EIO`，与长度无关。
- 同机 `NT_FPREGSET` 上限 512、`NT_X86_XSTATE` 上限 2688（CPU 决定）；
  同样要求 8 的倍数、超长截断、短读按长度返回。
- 实验代码与原始输出：`docs/team/experiments/regset_iovlen.c` / `.md`。

**结论**：`iov_len % 8 != 0 → EINVAL` 这个检查是对的。我开始以为 Linux 不要求对齐，实测推翻了；有效长度 = `min(iov_len, regset 大小)`；长度 0 要成功。

#### 调用链

```
ptrace(GETREGSET/SETREGSET, tid, addr=regset, data=&iov)
  → sys_ptrace 的 PTRACE_GETREGSET / PTRACE_SETREGSET 分支（syscall/ptrace.rs）
    1. addr 必须是 NT_PRSTATUS（1），否则 EINVAL
    2. get_tracee(tid)                 → 不在表里 ESRCH（“表就是权限”）
    3. 读 iovec：iov_base = *(usize*)data，iov_len = *(usize*)(data+8)
    4. iov_len % 8 != 0                → EINVAL
    5. effective_len = min(iov_len, size_of::<CUserRegsStruct>())
    6. ptrace_get_regs()               → 取 stop 快照（没停则 ESRCH）
    GET: 7. 把 27 个字段逐个 to_ne_bytes() 写进 [u8; 216]（不依赖 unsafe）
         8. write_bytes(iov_base, &bytes[..effective_len])   → 失败 EFAULT
         9. 把 effective_len 写回 iovec.iov_len
    SET: 7. 读用户给的 effective_len 字节
         8. 以 8 字节为一个字，覆盖 effective_len/8 个字（其余寄存器不变）
         9. ptrace_set_regs(regs) 写回状态层
        10. 写回 iovec.iov_len
```

#### NT_PRSTATUS 的 216 字节布局（x86-64）

| 偏移 | 字段 | 偏移 | 字段 | 偏移 | 字段 |
|---|---|---|---|---|---|
| 0 | r15 | 72 | r8 | 144 | rflags |
| 8 | r14 | 80 | rax | 152 | rsp |
| 16 | r13 | 88 | rcx | 160 | ss |
| 24 | r12 | 96 | rdx | 168 | fs_base |
| 32 | rbp | 104 | rsi | 176 | gs_base |
| 40 | rbx | 112 | rdi | 184 | ds |
| 48 | r11 | 120 | orig_rax | 192 | es |
| 56 | r10 | 128 | rip | 200 | fs |
| 64 | r9 | 136 | cs | 208 | gs |

27 个 8 字节字段，顺序与 Linux `struct user_regs_struct` 一致；GDB 按这个顺序解析。

#### 错误码

| 情况 | errno | 由谁返回 |
|---|---|---|
| 不认识的 regset id | `EINVAL` | syscall 层 |
| `iov_len` 不是 8 的倍数 | `EINVAL` | syscall 层 |
| iovec 的地址/缓冲区不可访问 | `EFAULT` | `read_val` / `write_bytes` |
| tid 不是本 tracer 的 tracee | `ESRCH` | `get_tracee` |
| tracee 没有停 | `ESRCH` | `check_ptrace_stopped` |
| SETREGSET 寄存器值不合法 | `EIO` | arch 层校验 |

#### 测试设计：`getregset_basic.c`

用例直接来自上面的实测表：216 读成功、8/104 短读前缀一致、100 → EINVAL、
4096 截断到 216、0 成功、未知 regset → EINVAL、SETREGSET 改 `rip` 再读回
（读完恢复原值）、对没 trace 的进程 → ESRCH。

12/15 容器验证：`getregset_basic` **25/25** 通过（`make run_kernel ENABLE_REGRESSION_TEST=true`）。

#### 安全点

- 用户 `iov_len` 不可信：先 `min` 到 216，再切切片；不能直接拿用户长度做下标。
- 用户指针不可信：`read_val`/`write_bytes` 失败即返回 `EFAULT`，不影响内核状态。
- 写入是“逐字段显式序列化”，不用 `unsafe`、也不用 `transmute`。

#### FPU 盒子：NT_FPREGSET / NT_X86_XSTATE（P2-3）

**实测（WSL2 6.6.87.2）**

| iov_len | NT_FPREGSET（GET） | NT_X86_XSTATE（GET） |
|---|---|---|
| 0 | 成功，len=0 | 成功，len=0 |
| 8 / 104 | 成功，按长度 | 成功，按长度 |
| 100 | **EINVAL** | **EINVAL** |
| 512 | 成功，len=512 | 成功，len=512 |
| 832 / 1024 | 成功，len=512（截断） | 成功，按长度 |
| 2688 | 成功，len=512（截断） | 成功，len=2688 |
| 4096 / 8192 | 成功，len=512（截断） | 成功，len=2688（截断） |

- 规则与 `NT_PRSTATUS` 相同：8 的倍数、0 成功、超长截断、短读按长度；
- `NT_FPREGSET` 固定上限 **512**；`NT_X86_XSTATE` 大小**由 CPU 决定**（本机 2688）；
- 实验代码与结果：`docs/team/experiments/regset_fpu.c` / `.md`。

**状态层（P1 的地盘）**

- `TraceeState` 新增 `fpu_context: Option<FpuContext>`；
- `do_ptrace_stop` 保存：`state.fpu_context = Some(supp.fpu().get())`
  （`CpuSync::get()` 会先把 CPU 上的最新值写回，再克隆）；
- 继续时恢复：`supp.fpu().set(state.fpu_context.take().unwrap())`；
- 被 SIGKILL 打断的分支：和 `user_context` 等一起 `state.fpu_context = None`；
- **detach 时不要清**：detach 只把 `is_stopped` 置 false 并唤醒；tracee 醒来后会走
  `do_ptrace_stop` 的收尾，那里会 `take()` 这份快照来恢复 FPU；提前清会
  在 `unwrap` 处 panic。
- 读取接口：`PosixThread::ptrace_get_fpu_bytes` / `ptrace_set_fpu_bytes`
  → `TraceeStatus::get_fpu_bytes` / `set_fpu_bytes`（都在锁内检查 stopped，
  没停返回 `ESRCH`）；`set_fpu_bytes` 先检查长度，超长返回 `EINVAL`，避免切片 panic。

**syscall 层**

- GET/SETREGSET 都按 `addr` 分支：`NT_PRSTATUS` / `NT_FPREGSET | NT_X86_XSTATE` / 其它 `EINVAL`；
- GET：`available_len` 对 FPREGSET 取 `min(fpu.len(), 512)`，XSTATE 取 `fpu.len()`；
  `effective_len = min(iov_len, available_len)` 并写回 `iov_len`；
- SET：读入 `effective_len` 字节后调 `set_fpu_bytes`，同样写回 `iov_len`；
- 错误码沿用上面的表（EINVAL / EFAULT / ESRCH）。

**测试**：`getregset_fpu.c`——FPREGSET=512、大缓冲截断、XSTATE 实测大小、短读、
未对齐 EINVAL、0 成功、SET 往返、非 tracee ESRCH。

**局限**

- XSTATE 的内容布局由 CPU 决定；SET 目前不做 `xstate_bv` 合法性校验
  （Linux 对非法状态可能返回 `EIO`）；
- FPREGSET 就是 XSAVE 区的前 512 字节（FXSAVE 兼容区）。

#### 学习路线（怎么读这段代码）

先顺着调用链走一遍：`syscall/ptrace.rs` 的两个分支（GET/SET），对着本节前面那 9 步看；再回到 `ptrace_get_regs` / `ptrace_set_regs`，弄清楚快照从哪来；然后看 `arch/x86/ptrace.rs` 的 `CUserRegsStruct` 和 `from_regs`/`apply_to`，确认 27 个字段的顺序；最后拿 `experiments/regset_iovlen.c` 改 `iov_len` 跑一下，看 errno 和写回值怎么变。改长度比背规则好记。

#### 局限

- 只实现 x86-64；`NT_PRSTATUS` 与两个 FPU 盒子，其它 regset 返回 `EINVAL`。
- iovec 的两个字段用两次 `read_val` 读取（而不是一次读 struct），
  是因为用户空间结构体对齐未知；行为等价。
- SETREGSET 的“值合法性”校验依赖 arch 层，和 Linux 的细节可能还有差异。

### 4.4 SYSCALL 停

#### 停在哪里

`thread/task.rs:83-92` 的用户态返回路径：

```rust
ReturnReason::UserSyscall => {
    ctx.thread_local.set_orig_syscall_ret(Some(user_ctx.syscall_ret()));
    let res = ctx.posix_thread.ptrace_may_stop_on_syscall(&ctx, user_ctx);
    if !matches!(res, PtraceStopResult::Interrupted) {
        handle_syscall(&ctx, user_ctx);
        ctx.posix_thread.ptrace_may_stop_on_syscall(&ctx, user_ctx);
    }
}
```

- 入口停：`handle_syscall` 之前；此时 syscall 号还在 `rax`，`orig_syscall_ret` 刚被记下。
- 出口停：`handle_syscall` 之后；返回值已经在 `rax`，`orig_syscall_ret` 仍是调用号。
- 只有 tracer 存在且 `state.is_tracing_syscall` 为真才停（`PosixThread::ptrace_may_stop_on_syscall` 在 `ptrace/mod.rs:107`，转到 `TraceeStatus` 的 `:593-610`）；这个标志由上次 `PTRACE_SYSCALL` 置上、`PTRACE_CONT` 清掉（`ptrace/mod.rs:827`）。
- 两次停之间如果被 `SIGKILL` 打断，走 `do_ptrace_stop` 的 `Interrupted` 分支，不出第二次停。

#### `orig_rax` 与 `rax`

- 进入 syscall 时 `thread_local.orig_syscall_ret = Some(rax)`（`task.rs:85`）；
- `do_ptrace_stop` 把它复制到 `TraceeState.orig_syscall_ret`（`ptrace/mod.rs:639`）；
- `GETREGSET`/`GETREGS` 读出的 `orig_rax` 来自这个字段（`ptrace/mod.rs:845`）；`SETREGSET` 修改它（`:866`）；继续时通过 `thread_local` 传递（`:692`）。
- 所以 entry 停时 `orig_rax` = 调用号、`rax` 仍是用户态调用号；exit 停时 `orig_rax` 仍是调用号、`rax` 是返回值。

#### `PTRACE_O_TRACESYSGOOD`

- `ptrace/util.rs:219-225` 的 `PtraceWaitStatus::from_syscall`：没有这个选项时 `wait` 看到 `SIGTRAP`；打开后是 `SIGTRAP | 0x80`。
- `siginfo` 的 `si_code` 用同一个值（`util.rs:237-242`），这样 `waitid`/`GETSIGINFO` 也能区分 syscall 停和普通 SIGTRAP。
- `SIGTRAP` 本身仍然会产生；`TRACESYSGOOD` 只是给 wait status 加 0x80，让 tracer 不用猜。

#### 验证

- `test/initramfs/src/regression/process/ptrace/ptrace.c:476` 的 `ptrace_syscall_stop_wait_continue` 9/9：`TRACEME → SIGSTOP → SETOPTIONS(TRACESYSGOOD) → SYSCALL → 等 SIGTRAP|0x80（entry）→ SYSCALL → 等 SIGTRAP|0x80（exit）→ CONT → 退出`。
- 整套 `./ptrace/ptrace`：17 个用例、142 条断言全过（12/15）。
- 已知缺口：`PTRACE_GET_SYSCALL_INFO` 还没有实现；当前 GDB/strace 用的是 `PTRACE_GETREGS(GETREGSET)`/`PTRACE_SYSCALL` 这条路。

### 4.5 安全门（P1-4）

#### 调用链

```
ptrace(ATTACH, tid)
  → sys_ptrace: PTRACE_ATTACH 分支（syscall/ptrace.rs:48-65）
    → pid_table 找线程（不存在 → ESRCH；已退出 → ESRCH）
    → do_ptrace_attach（syscall/ptrace.rs:176）
        1. tracer 不是主线程          → EOPNOTSUPP
        2. 同一进程（含 attach 自己）  → EPERM
        3. check_alien_access_from(ATTACH_WITH_REAL_CREDS)（alien_access.rs:15）
             → capability LSM（capability.rs:51）：uid/gid 全等 或 CAP_SYS_PTRACE
             → Yama LSM（yama.rs:27）：scope 0 放行 / 1 祖先或 CAP / 2 仅 CAP / 3 一律拒绝
        4. attach_to → set_tracer（已有人 trace → EPERM）
```

**其余请求的权限就是 `tracees` 表本身**：`get_tracee(tid)` 不在表里 → `ESRCH`
（`ptrace/mod.rs:305`）。它们不再经过 capability/Yama——因为“能操作”等价于“你正在 trace 它”。

#### 负向测试（`negative.c`）

| 用例 | 期望 errno | 证明什么 |
|---|---|---|
| attach 自己 | `EPERM` | 同进程门（`do_ptrace_attach` 第 2 条） |
| attach 不存在的 tid | `ESRCH` | `pid_table` 查不到 |
| 对已 trace 的线程再次 ATTACH | `EPERM` | `set_tracer` 拒绝；且关系不被破坏（随后 DETACH 成功） |
| detach 一个没被 trace 的进程 | `ESRCH` | `tracees` 表查不到 |
| GETREGS 一个没被 trace 的进程 | `ESRCH` | 同上（表就是权限） |
| 非 tracer 的另一进程对 tracee 调 GETREGS / DETACH | `ESRCH` | 即使同 uid、同权限，不在表里也操作不了 |
| 非祖先的 tracer（target 和 tracer 都降为 uid/gid 1000） | `EPERM` | capability 门放行（同 uid）后，Yama scope=1 因“非祖先”拒绝 |

> `detach_basic.c` 还覆盖：跑着时 DETACH→`ESRCH`、重复 DETACH→`ESRCH`；
>两个文件开头用 `SKIP_TEST_IF(scope == 3)` 处理 Yama 的 NoAttach 配置。
>非祖先用例只在 scope=1 时执行（0/2 的语义不同），并且需要 root 来把两个子进程降到
>uid/gid 1000。

#### 已知缺口

1. **非主线程 tracer (EOPNOTSUPP)**：已由 `test/initramfs/src/regression/process/ptrace/negative.c` 中的非主线程 attach 用例覆盖；`ptrace/Makefile` 已增加 `-lpthread`，在 Asterinas guest 中 `test_negative` 为 24/24 通过。
2. **scope=3 的拒绝行为**：`YamaScope::NoAttach` 一旦设置不可降回（`yama.rs:88-99`），
   会污染同一进程后续的测试，所以只做跳过、不主动设置。

---

### 4.6 状态机不变量（P1-3）

> 目的：把“状态机不能出现的组合”写成 `debug_assert`。一旦有人改坏了某条迁移，
> debug 构建会在原地报错，而不是等 `wait` 返回奇怪的 errno 再回头查。

#### 不变量

| # | 不变量 | 靠什么保证 | 检查点 |
|---|---|---|---|
| I1 | `is_stopped` 为真时，`state.tracer` 必须还在 | 只有看到 tracer 的线程才会停；detach 在关灯前断关系 | `do_ptrace_stop` 关灯后、`wait`、`check_ptrace_stopped`、`detach_locked` 入口 |
| I2 | `is_stopped` 为真时，账本（`state.signal`）不能是 `Empty` | stop 先 `stop()` 再关灯；resume/detach 在关灯前处理账本 | 同上 |
| I3 | x86 上 `is_stopped` 为真时，`user_context` / `fs_base` / `gs_base` / `fpu_context` 必须都有快照 | `do_ptrace_stop` 先拍快照再关灯，收尾才 `take()` | 同上 |
| I4 | `tracer.tracees` 里有 tid ⇔ `tracee.state.tracer` 指向这个 tracer | `attach_to` 同时插表和 `set_tracer`；detach 同时断两边 | `attach_to` 插表后（摘表一侧不再断言，见下） |
| I5 | `is_stopped` 为假时，账本不能停在 `Pending/Consumed`（只能是 `Empty` 或 `Injected`） | resume / `PTRACE_DETACH` 会 clear 或 inject；SIGKILL 打断会 clear | `resume` 关灯后、`detach_tracer_stopped_with`、`do_ptrace_stop` 的 Interrupted 分支 |

#### 为什么只断言这些瞬间

- **I1–I3 只在“停着”时断言**：`resume` / DETACH 会先把灯关掉，tracee 醒来后才在
  `do_ptrace_stop` 收尾里 `take()` 走快照。中间那一小段“没停但快照还在”是正常的，
  断言“没停必须没有快照”会误报。
- **I5 不要求“没停就必须是 Empty”**：带信号继续/分离时账本是 `Injected`，
  要等 tracee 醒来才被取走。所以允许 `Empty` 或 `Injected`，拒绝 `Pending/Consumed`。

#### 检查点（代码位置）

- `TraceeStatus::debug_assert_invariants`（`ptrace/mod.rs`）：I1–I3；调用在
  `do_ptrace_stop` 关灯后、`wait` 入口、`check_ptrace_stopped`（所有读现场的入口都经过它）、
  `detach_locked` 入口。
- `TraceeStatus::debug_assert_running_invariants`：I5；调用在 `resume` 关灯后、
  `detach_tracer_stopped_with`、`do_ptrace_stop` 的 SIGKILL 打断分支。
- I4：`attach_to` 插表后断言 tracee 的 tracer 就是当前 tracer。
  **摘表一侧不做断言**：detach 释放 state 锁之后、摘表完成之前，
  别的 tracer 可能已经把同一个 tracee 重新 attach 上，这时“tracee 的 tracer 为空”
  会误报；改为只在“两端都持锁”的 attach 路径断言。
  （实现注意：`tracees.insert(tracee_tid, tracee_thread)` 之后不能再用原来的
  `tracee` 引用，断言里要从 map 里按 tid 取一次 tracee；否则编译器报 E0505。）
- `set_tracer` 成功后断言 Weak 还能升级（防止把已经退出的 tracer 写进去）。

#### 为什么是 `debug_assert!`

这些是“我们自己的不变量”，不是用户输入。release 构建不该为它们付开销；
debug 构建（容器里的 `make kernel` 默认）会在第一次违反时就 panic，方便定位。
用户输入的错误仍然通过 `Errno::ESRCH / EPERM / EINVAL` 返回，不走断言。

#### 验证（12/15，容器；当时 negative 为 16 项）

```
test_negative         summary: 16 tests passed, 0 tests failed
test_attach_basic     summary:  7 tests passed, 0 tests failed
test_detach_basic     summary: 35 tests passed, 0 tests failed
test_getregset_basic  summary: 25 tests passed, 0 tests failed
test_getregset_fpu    summary: 27 tests passed, 0 tests failed
```

#### 已知缺口

- 目前没有。`fpu_context` 的断言已随 FPU（#16）合入，I3 现在也要求它有快照；
  detach 时不要提前清（tracee 醒来要靠它恢复），约定见 §4.3 的 FPU 小节。

## 5. Rust / OSTD 安全论证

> 这一节回答：ptrace 要碰“用户指定地址 + 跨进程内存”，在星绽的 framekernel 里为什么不会变成裸指针/unsafe 问题。

1. **`kernel/` 里零 `unsafe`**
   - `kernel/core/src/lib.rs:8` 有 `#![deny(unsafe_code)]`；
   - 实测（当前 main）：
     ```bash
     grep -rnE '\bunsafe[[:space:]]*\{|\bunsafe[[:space:]]+fn' kernel/ --include=*.rs | wc -l
     # 0
     ```
   - 源码注释里出现的“unsafe”字样不算；`kernel/` 内没有 unsafe 块或 unsafe fn。
2. **跨进程内存走 `VmIo`，不碰裸指针**
   - 公共地址读写（iovec、regs 等）由 `CurrentUserSpace` 完成（`kernel/core/src/context.rs:43`；`Context::user_space()` 在 `:35`；`:224` 实现 `VmIo`）；
   - tracee 的任意地址用 `Vmar::read_alien` / `write_alien`（`kernel/core/src/vm/vmar/vmar_impls/access_alien.rs:30/55`）；入口 `peek_data` / `poke_data`（`ptrace/mod.rs:936/955`）只构造 `VmReader`/`VmWriter`，失败返回 `EIO`（`:951`、`:970`）；
   - 地址合法性由 `Vmar`/`VmSpace` 检查，ptrace 代码不直接解引用用户地址；`VmIo` trait 在 `ostd/src/mm/io/mod.rs:70`。
3. **TCB 没有变大**
   - `unsafe` 仍只在 `ostd/`；本项目的 ptrace 改动只落在 `kernel/core/`，没有往 `ostd/` 加 ptrace 专用的 `unsafe`（`git log --since=2026-11-28 -- ostd` 为空）；
   - 状态层用的都是安全 API：`Arc`/`Weak`、`Mutex`、`AtomicBool`、`UserContext`、`FpuContext`、`VmIo`。
4. **用户输入不靠 panic**
   - `iov_len % 8 != 0` → `EINVAL`（`syscall/ptrace.rs:145`、`:224`）；有效长度取 `min(iov_len, regset_size)`；未知 regset → `EINVAL`；未知 request → `EIO`（`:33-34`）；无效 options → `EINVAL`（`:315`）；
   - 内存读写失败 → `EIO`（`ptrace/mod.rs:951`、`:970`）；不在 tracee 表里/没停 → `ESRCH`；权限不通过 → `EPERM`；
   - 内部状态不变量（I1–I5，§4.6）才用 `debug_assert`；用户输入的错误不会走到这些断言。
5. **负向覆盖与还没做的**
   - 已覆盖：`negative` 24/24（self-attach、重复 attach、未 trace 的 GETREGS/DETACH、非 tracer 操作，以及 12/20 新增的非主线程 tracer 用例），以及非祖先 EPERM 7/7（§4.5）；
   - 还没做：随机地址/长度的系统 fuzz；`PTRACE_GET_SYSCALL_INFO`、SEIZE/INTERRUPT、clone 家族事件、硬件观察点不在本次范围（§9）。

---

## 6. 测试与一致性（含对比分析）

> TODO(P3, 12/18)。

### 6.1 回归测试

- 基线 24 个 ptrace 用例（x86_64）；
- 新增：ATTACH/DETACH、GETREGSET/SETREGSET、安全负向；
- 命令：`make run_kernel AUTO_TEST=regression`，看 `qemu.log`。

### 6.2 kselftest（部分通过，原因如下）

- 结论：`x86:ptrace_syscall_64` 在本项目的 kselftest 构建中**没有被编出来**，无法做“解屏蔽”验证。
- 原因：Linux v6.18 的 `tools/testing/selftests/x86/Makefile` 把 `ptrace_syscall` 放在
  `TARGETS_C_32BIT_NEEDED`，只有 `CAN_BUILD_I386` 和 `CAN_BUILD_X86_64` 同时为 1 时才加入
  64 位列表；Nix 的 kselftest-6.18 构建里没有任何 `_32` 测试（24 个 x86 条目，`_32` 计数为 0），
  所以 `ptrace_syscall_32` / `ptrace_syscall_64` 都不在 `kselftest-list.txt` 中，selector 报
  `Error: unknown kselftest test: x86:ptrace_syscall_64`。
- 而且 `x86/ptrace_syscall.c` 的 `main()` 一上来就跑 `test_sys32_regs(do_full_int80)`（int 0x80）；
  Asterinas 没有 32 位兼容（只支持现代 `syscall` 指令的 64 位应用），即便编出来也不会过。
- 替代证据：`test/initramfs/src/regression/process/ptrace/ptrace.c` 的
  `test_ptrace_syscall_stop_wait_continue`（9/9）覆盖 `PTRACE_SYSCALL` 入口/出口 +
  `PTRACE_O_TRACESYSGOOD`；整个 `ptrace` 测试二进制 17 个用例、142 条断言全过。
- 同 blocklist 里的 `x86:single_step_syscall_64` 能编出来，但实测 0/1（失败），也不能当证据。
- 复现命令：
  `CONFORMANCE_TEST_SELECTOR=x86:ptrace_syscall_64 make run_kernel AUTO_TEST=conformance CONFORMANCE_TEST_SUITE=kselftest`
  → `Error: unknown kselftest test: x86:ptrace_syscall_64`。
- 上游依据：[x86/Makefile (v6.18)](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/tools/testing/selftests/x86/Makefile?h=v6.18)、
  [x86/ptrace_syscall.c (v6.18)](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/tools/testing/selftests/x86/ptrace_syscall.c?h=v6.18)。

### 6.3 与 Linux 的差分

实验程序：`test/initramfs/src/regression/process/ptrace/diff_matrix.c`。同一段 C 程序分别在 Linux 对照组（Docker 容器，宿主机 WSL2）和 Asterinas（QEMU）中运行，比较 `{request, ret, errno, wait status}`。原始输出与环境见 `docs/team/experiments/diff_matrix.md`。

| 场景 | 输入 | Linux | 星绽 | 是否一致 |
|---|---|---|---|---|
| A attach 自己 | `PTRACE_ATTACH(getpid())` | ret=-1, errno=1 (EPERM) | ret=-1, errno=1 (EPERM) | 一致 |
| B 重复 attach 已跟踪进程 | 同一 tracer 第二次 attach | 第一次 ret=0；第二次 ret=-1, errno=1 (EPERM) | 第一次 ret=0；第二次 ret=-1, errno=1 (EPERM) | 一致 |
| C attach 不存在的 tid | 已退出子进程的 pid | ret=-1, errno=3 (ESRCH) | ret=-1, errno=3 (ESRCH) | 一致 |
| D detach 未被跟踪进程 | 未 attach 的 pause 子进程 | ret=-1, errno=3 (ESRCH) | ret=-1, errno=3 (ESRCH) | 一致 |
| E GETREGSET `iov_len=100` | `NT_PRSTATUS` | ret=-1, errno=22 (EINVAL)，iov_len 保持 100 | ret=-1, errno=22 (EINVAL)，iov_len 保持 100 | 一致 |
| E GETREGSET `iov_len=8` | `NT_PRSTATUS` | ret=0，iov_len 写回 8 | ret=0，iov_len 写回 8 | 一致 |
| E GETREGSET `iov_len=104` | `NT_PRSTATUS` | ret=0，iov_len 写回 104 | ret=0，iov_len 写回 104 | 一致 |

**差异分类：**
- **真 bug**：无。7 个对比点在 Linux 与星绽上返回值、errno、iov_len 全部一致。
- **已知差异**：无。
- **语义取舍**：无。

**补充发现（以实测为准）：**
Linux 实测 `NT_PRSTATUS` 在 `iov_len=100` 时返回 `EINVAL`，说明仍要求 `iov_len` 为 8 字节的倍数；这与手册 §2.2 中“Linux 不做对齐要求、100 会成功”的描述不一致。差分文档以真实 Linux 输出为准，因此星绽保留 `iov_len % 8` 的对齐检查是正确的。

**回归测试：**
在 Asterinas guest 中同时验证了 P1 已有测试：`attach_basic` 7/7 通过，`detach_basic` 35/35 通过，未发现回归。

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

> 数据来源：`docs/team/experiments/perf.md`，测试程序：`test/initramfs/src/regression/process/ptrace/perf_bench.c`。
> 计时统一使用 `clock_gettime(CLOCK_MONOTONIC)`。Linux 每个指标跑 3 次取中位数；Asterinas 在 QEMU 下因模拟开销大，样本数下调且只跑 1 次。

### 环境
- **Linux 对照组**：Docker 容器（`osdk-dev` 镜像），宿主机 WSL2；`uname -a`: `Linux pp 6.18.58.1-microsoft-standard-WSL2 ... x86_64 x86_64 x86_64 GNU/Linux`；CPU：13th Gen Intel(R) Core(TM) i9-13980HX，32 CPUs；`yama ptrace_scope=1`。
- **Asterinas (QEMU)**：`make run_kernel ENABLE_REGRESSION_TEST=true`；QEMU x86_64 guest。

### 指标与结果

| 指标 | 方法 | 星绽 (QEMU) | Linux | 说明 |
|---|---|---|---|---|
| attach 延迟 | `clock_gettime` 包裹 `PTRACE_ATTACH` + `waitpid`，再 kill 清理 | 46.6 µs（N=10，跑 1 次） | 22.5 µs（N=100，跑 3 次取中位数） | Linux 3 次范围 20.4–24.1 µs；受调度影响，注明环境；QEMU 样本下调 |
| stop→cont 往返 | tracee `raise(SIGSTOP)`，父进程 `PTRACE_CONT` + `waitpid` 计时 | 24.9 µs（N=50，跑 1 次） | 30.0 µs（N=500，跑 3 次取中位数） | Linux 3 次范围 29.7–32.4 µs |
| 每次 syscall 跟踪开销 | `PTRACE_SYSCALL` 跟踪 N 次 `getpid`，对比无 tracer 基线；每次 syscall 有 entry+exit 两次 stop | 41.4 µs/syscall（20.7 µs/stop；N=200，跑 1 次） | 57.5 µs/syscall（28.8 µs/stop；N=2000，跑 3 次取中位数） | Linux 3 次范围 55.8–60.3 µs/syscall |

### 结论
- Linux 三次运行波动：attach 中位数 22.5 µs（20.4–24.1 µs），stop→cont 中位数 30.0 µs（29.7–32.4 µs），PTRACE_SYSCALL 中位数 57.5 µs/syscall（55.8–60.3 µs/syscall）。
- Asterinas QEMU 只测了 1 次且样本较少（10/50/200），结果分别为 46.6 µs、24.9 µs、41.4 µs/syscall；与 Linux 数量级一致，但环境和样本数不同，绝对值仅作参考。
- 12/21 复核（同一命令 `perf_bench 10 50 200`）：attach+wait 74.2 µs、stop→cont 63.6 µs、syscall 88.9 µs/syscall。与上表单次值有差异，进一步说明 QEMU 小样本单次采样波动明显；两组结果仍处于同一数量级，绝对值不宜作为严格结论。
- 复现命令：Linux `/tmp/perf_bench 100 500 2000`（跑 3 次）；Asterinas guest `/test/process/ptrace/perf_bench 10 50 200`。

---

## 8. 创新点（claim → mechanism → evidence）

> 状态（12/15 晚）：已落地的是“状态机不变量 + 负向测试 + 真实 GDB/strace 验收”；§8.1 的 A-lite、§8.2 的差分/性能在 12/16–12/19 落地。
> 当前对评委最有说服力的三条差异见 `README.md` 的“创新点与我们的不同”。

### 8.1 类型状态化的调试会话（A-lite）

- **主张**：把 attach/detach 协议编码进 Rust 类型，让“detach 后误用”在编译期不可表达。
- **机制**：用户态 `ptrace-rs` 的 `DebugSession<Attached>`；`detach(self)` 消耗 self；
  内核侧在 stop/resume/detach 加状态不变量断言。
- **证据**：`tools/ptrace-rs` 的 `compile_fail` doctest 两个负例（`Attached` 直接 `read_regs`、`Detached` 再 `read_regs`），类型层正例覆盖 attach→wait→read_regs→detach；`cargo test` 全部通过。见 `docs/team/experiments/ptrace_rs.md`。
- **局限**：内核侧不重写结构，只加断言；当前 A-lite 是类型状态原型，`attach`、`wait`、`read_regs`、`detach` 尚未调用真实 ptrace 系统调用，`cont`、`single_step` 尚未实现；trybuild 也暂以 `compile_fail` doctest 代替。后续继续补齐。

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

# 6. A-lite 类型状态测试
cd tools/ptrace-rs && cargo test
# 期望：1 passed；2 compile_fail doctest passed
```
