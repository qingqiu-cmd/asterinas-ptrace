# 星绽 ptrace 设计文档

本文档介绍星绽（Asterinas）对 Linux ptrace 机制的实现与验证，按“背景与问题—现状—总体设计—关键实现—安全论证—测试与对比—性能—创新点—局限—复现”的顺序展开。文中代码位置以当前 `main` 为准；代码重构后以函数名和文件名定位。

---

## 1. 背景与问题

Linux 的调试器 GDB 和系统调用跟踪器 strace 都建立在 `ptrace(2)` 之上。所谓 ptrace，是指内核向调试器提供的一组进程跟踪接口：在得到内核许可之后，一个进程（tracer）可以暂停另一个进程（tracee），读写它的内存和寄存器，令其单步执行，并在系统调用入口或出口停下来。

星绽（Asterinas）是用 Rust 编写、兼容 Linux ABI 的 framekernel。它的 `ostd/` 是唯一允许 `unsafe` 的框架层，`kernel/` 必须保持 safe Rust。在这样的约束下实现 ptrace，需要同时回答两个问题。

第一是语义一致性。ptrace 是一个多状态协议，attach、stop、wait、cont、detach 之间有严格的迁移关系，返回值和错误码必须与 Linux 一致；否则 GDB、strace 会在错误的时刻等待、恢复或放弃跟踪。实现者不能只让单个请求“能返回”，还必须让整个会话的生命周期与 Linux 对齐。

第二是安全边界。ptrace 是内核中少见的“用户指定地址 + 跨进程”访问路径。在 C 内核里，这通常依靠程序员自觉遵守约束；在 framekernel 里，它必须通过 OSTD 提供的安全抽象（`VmIo`、`VmReader`、`VmWriter`）来完成，避免让用户地址进入内核的裸指针路径。

本作品的目标，是在星绽上补齐 GDB、strace 所需的最小 ptrace 集合，用回归测试、kselftest 和与 Linux 的差分测试验证兼容性，并给出 Rust/framekernel 下的安全论证与创新点。

---

## 2. 现状与基线审计

### 2.1 代码组织

ptrace 的实现分散在内核的几个层次中。请求先从系统调用入口进入，再由状态层维护 tracer 与 tracee 的关系，x86 架构代码负责寄存器布局，停止路径负责保存和恢复现场，权限判定则复用现有的 capability 与 Yama 机制。各部分的职责如下表所示。

| 层 | 文件 |
|---|---|
| 请求分发 | `kernel/core/src/syscall/ptrace.rs` |
| 状态与 stop/resume | `kernel/core/src/process/posix_thread/ptrace/mod.rs` |
| options/event/wait 编码 | `kernel/core/src/process/posix_thread/ptrace/util.rs` |
| x86 ABI 映射 | `kernel/core/src/arch/x86/ptrace.rs` |

### 2.2 基线能力与本次实现

星绽 0.19.0 的基线已经支持 TRACEME、PEEK/POKE{TEXT,DATA,USER}、CONT、KILL、SINGLESTEP、GETREGS/SETREGS、SYSCALL、SETOPTIONS、GETEVENTMSG 和 GETSIGINFO，也已经具备 EXEC/EXIT 事件停、`PTRACE_O_EXITKILL`、`TracerPid` 以及 wait 侧的 ptrace-stop 编码。基线审计时，ATTACH、DETACH、GETREGSET/SETREGSET、SEIZE/INTERRUPT/LISTEN、GETSIGMASK/SETSIGMASK、GET_SYSCALL_INFO、FPU 寄存器、硬件观察点（DR）和 clone 家族事件停都还没有实现。

本作品在基线上补齐了 ATTACH、DETACH、GETREGSET/SETREGSET 以及 NT_PRSTATUS、NT_FPREGSET、NT_X86_XSTATE 所需的寄存器快照与恢复。SEIZE/INTERRUPT/LISTEN、GETSIGMASK/SETSIGMASK、GET_SYSCALL_INFO、硬件观察点和 clone 家族事件停仍不在本次实现范围内，具体边界见第 9 节。

### 2.3 权限模型

权限判定沿用星绽已有的安全门。ATTACH 先经过 `PosixThread::check_alien_access_from`，依次检查 capability LSM（uid/gid 或 `CAP_SYS_PTRACE`）和 Yama（scope 0/1/2/3）；其他请求则依赖 tracer 的 `tracees` 表，表中存在对应关系才允许继续。

---

## 3. 总体设计

本作品把 ptrace 看成一个由请求分发、状态维护、现场保存和权限判定共同组成的协议。请求进入内核以后，首先要根据请求类型确定操作对象，再由状态层检查当前会话处于什么阶段，最后由架构相关的代码完成寄存器、内存或信号方面的动作。本节先说明各层的职责，再讨论贯穿这些操作的状态机和权限规则。

### 3.1 分层

总体结构如图 3-1 所示。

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

各层的实现位置与职责如表 3-1 所示。

| 层 | 位置 | 作用 |
|---|---|---|
| 请求分发 | `syscall/ptrace.rs:26` | 解析 `request/tid/addr/data`，按 `PtraceRequest` 分发 |
| 状态层 | `ptrace/mod.rs:451` 的 `TraceeStatus`、`:1000` 的 `TraceeState` | tracer 关系、stop 状态、停止信号记录、运行/停止切换 |
| x86 ABI | `arch/x86/ptrace.rs:27` 的 `CUserRegsStruct`、`:62` 的 `from_regs`、`:98` 的 `apply_to` | `user_regs_struct` 与 `UserContext` 互转 |
| 停止路径 | `thread/task.rs:83`、`ptrace/mod.rs:616` 的 `do_ptrace_stop` | 停在哪里、怎么等唤醒、怎么恢复现场 |
| 权限 | `process/posix_thread/alien_access.rs:15`、`security/lsm/modules/capability.rs:28`、`yama.rs:42` | capability、Yama scope |
| 内存 | `vm/vmar/vmar_impls/access_alien.rs:30/55`、`ostd/src/mm/io/mod.rs:70` | 跨进程读写，不碰裸指针 |

从表中可以看出，ptrace 的状态与现场主要保存在状态层和停止路径中，架构代码只负责寄存器布局的转换，权限判定则复用内核已有的安全模块。请求分发层本身不保存会话状态，它只负责把请求送到正确的处理分支。

### 3.2 状态机

ptrace 会话的状态迁移如图 3-2 所示。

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

这些状态的含义如下。

- **Idle**：`tracee_status` 尚未建立（`Once`），不存在 tracer。
- **Attached**：`tracer` 为 `Some`，`is_stopped=false`，tracee 可以运行。
- **Stopped**：`is_stopped=true`；`TraceeState.signal` 记录这次 stop 的信号，`event` 记录事件停，`user_context` 等字段保存现场。
- **Detached**：`tracer` 被清空，`tracees` 表中的对应项被删除，tracee 被唤醒。
- **Exited**：tracee 已经退出，tracer 侧清理 `tracees`。

状态迁移并不是由某一个请求单独决定的。`Idle → Attached` 需要 ATTACH 先经过 `pid_table` 查找、主线程检查、同进程检查和 `check_alien_access_from`（capability/Yama），再由 `set_tracer` 建立关系；其中任何一个条件不满足，都会分别返回 `ESRCH`、`EOPNOTSUPP` 或 `EPERM`（详见 §4.5）。

`Attached → Stopped` 也不由 `wait` 触发。停止是 `SIGSTOP`、事件或系统调用进入信号投递路径以后，由 `do_ptrace_stop` 完成的；`wait` 只是读取已经发生的 stop（`ptrace/mod.rs:127`）。同样，`Stopped → Attached` 由 `CONT`、`SYSCALL`、`SINGLESTEP` 触发，不处于 stop 时发出这些请求会返回 `ESRCH`（见 `check_ptrace_stopped`）。`Stopped → Detached` 由 `PTRACE_DETACH` 触发，没停着时返回 `ESRCH`；如果携带信号，还要把信号注入 tracee，具体见 §4.2。任何停止都可能被 `SIGKILL` 打断；这时 `do_ptrace_stop` 的 `Interrupted` 分支会清除现场和 FPU 快照，tracee 直接结束。

并非所有 stop 都来自信号。`PTRACE_O_TRACEFORK` 等选项会让 `do_ptrace_stop` 记录一个 `event`（`TraceeState.event`），而 `PTRACE_SYSCALL` 的停则由 `is_tracing_syscall` 打开（见 §4.4）。

由于 `tracees` 表和 `tracee_status` 会被多个路径同时访问，代码统一采用 **`tracer.tracees` → `tracee.tracee_status`** 的锁顺序（`ptrace/mod.rs:336`、`:400`、`:427` 都有注释；`wait` 也只读状态，遵守同一顺序）。这一约定是状态机能安全运行的前提。

### 3.3 权限矩阵

ATTACH 的公共入口位于 `do_ptrace_attach`，并按以下顺序检查：

- `tid` 不存在或已经退出 → `ESRCH`；
- tracer 不是主线程 → `EOPNOTSUPP`；
- tracer 与 tracee 在同一进程（包括 attach 自己）→ `EPERM`；
- 已经有人跟踪该进程 → `set_tracer` 返回 `EPERM`。

通过公共入口后，还需要经过 capability 和 Yama 两道检查（`check_alien_access_from`，`alien_access.rs:15`）。不同 tracer 情形下放行与否的矩阵如表 3-2 所示。

| tracer 情形 | capability（同 uid/gid 或 `CAP_SYS_PTRACE`） | Yama scope 0 | scope 1 | scope 2 | scope 3 |
|---|---|---|---|---|---|
| 同 uid/gid、祖先（无 CAP） | 通过 | ✅ | ✅ | ❌ | ❌ |
| 同 uid/gid、非祖先（无 CAP） | 通过 | ✅ | ❌ | ❌ | ❌ |
| 不同 uid/gid（无 CAP） | ❌ | ❌ | ❌ | ❌ | ❌ |
| 有 `CAP_SYS_PTRACE`（root） | 通过 | ✅ | ✅ | ✅ | ❌ |
| 自己 / 同一进程 | 公共门直接拒绝 | ❌ | ❌ | ❌ | ❌ |

capability 中的“同 uid/gid”要求 real、effective、saved 三组 uid 和 gid 全部一致（`security/lsm/modules/capability.rs:59-64`）。scope 0、1、2、3 分别对应 `Disabled`、`Relational`、`Capability`、`NoAttach`，判定位于 `security/lsm/modules/yama.rs:42-56`；其中 scope 3 即使有 `CAP_SYS_PTRACE` 也会拒绝（`:55`）。

其余请求（DETACH、GETREGS 等）不再重复经过 capability 与 Yama 检查。它们通过 `get_tracee` 查找 `tracees` 表：查不到就返回 `ESRCH`，查得到就说明 tracer 已经拥有该 tracee，因此可以认为“表就是权限”。测试方面，`negative.c` 的 24/24 用例与 `nonancestor` 的 7/7 用例见 §4.5；由于 `scope=3` 不可逆，测试只做跳过处理，不主动设置该值。

本节所描述的分层、状态迁移和权限矩阵，构成了后续各请求实现的共同基础。下面按照 ATTACH、DETACH、寄存器集合、系统调用停、权限检查和状态机不变量的顺序，分别讨论具体实现。

---

## 4. 关键实现

本节按照 ATTACH、DETACH、寄存器集合、系统调用停、权限检查和状态机不变量的顺序，讨论各项实现。对于每一项请求，重点说明它要完成什么功能、在什么条件下发生状态迁移、关键调用链经过哪些函数，以及出错时返回什么错误码。文中的行号以当前 `main` 为准；如果代码经过重构，应以函数名和文件名为准。

### 4.1 ATTACH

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

#### 登记与发信号的顺序

如果先发 `SIGSTOP`：

1. tracee 可能先停在 `do_ptrace_stop`，但 tracer 的 `tracees` 表里还没有它；
2. `do_ptrace_stop` 需要 `state.tracer()` 才知道通知谁，此时是 `None`，
   stop 会走 `NotTraced` 分支而没有被记录；
3. tracer 的 `wait` 找不到这个 tracee，返回 `ECHILD`/`ESRCH`。

所以顺序固定为：**权限 + 插表 → 发 SIGSTOP**。

#### SIGSTOP 的 `siginfo` 语义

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

#### `attach_basic.c` 的测试设计

| 步骤 | 作用 |
|---|---|
| 子进程 `for (;;) pause();` | 让 ATTACH 的目标是**运行中的线程**，而不是已经停住的 |
| 父进程 `sleep(1)` | 给子进程留出运行时间 |
| `PTRACE_ATTACH` | 建立关系 + 发 SIGSTOP；返回时 tracee 不一定已经停 |
| `waitpid` | 等“停住了”的通知，断言 `WIFSTOPPED && SIGSTOP` |
| `PTRACE_GETREGS` | 证明处于 ptrace-stop 且有寄存器快照；断言 `rip != 0` |
| `kill(SIGKILL)` | 还没有 DETACH，先杀掉收场 |
| `SKIP_TEST_IF(NoAttach)` | Yama scope=3 时直接跳过 |

#### 实现过程中遇到的问题

实现过程中主要遇到以下问题。

1. **`Error::ESRCH` 与 `Errno::ESRCH` 的区别**：`Error` 是错误对象，`Errno` 才是错误码；
   第一次写成了 `Error::ESRCH`，编译器直接报类型不匹配。
2. **漏了 `pid_table` import**：调用了 `pid_table::pid_table_mut()` 但 `use` 里没有它，
   编译器报 unresolved module。
3. **`parse_metadata!` 的 “cannot get metadata”**：
   `component::parse_metadata!()` 在编译 `aster-core` 时会 shell 出
   `cargo metadata`；那次网络抖动导致嵌套命令超时，proc macro panic。
   在容器中手动执行 `cargo metadata` 返回 rc=0，说明不是代码问题；
   重试或设置 `CARGO_NET_OFFLINE=true` 可以绕过。
4. **`VDSO_LIBRARY_DIR` 显示错误**：IDE 在宿主机运行，没有容器中的
   `VDSO_LIBRARY_DIR=/root/linux_vdso`；这是编辑器环境问题，不是代码问题。
5. **`wait` 不等于“让 tracee 停”**：停是 `SIGSTOP` + `ptrace_stop` 造成的，
   `wait` 只是读取已经发生的 stop。

#### 局限

- tracer 必须是主线程（当前 `EOPNOTSUPP` 限制）；
- `get_thread` 与 `is_exited` 之间仍有极小 race；
- `PTRACE_KILL` 目前没有检查“必须处于 stop”（这是既有行为，后续再评估）。

### 4.2 DETACH

#### 目标与状态迁移

```
stopped --DETACH(sig=0)----> running            （丢弃这次 stop 的信号）
stopped --DETACH(sig!=0)--> running + 投递 sig
running / 不是本 tracer 的 tracee / 已退出 --DETACH--> ESRCH（关系不变）
```

DETACH 是唯一一个解除跟踪关系后仍让 tracee 继续运行的请求。它同时修改 `tracees` 表、`TraceeState`、`is_stopped` 标志以及 tracee 的挂起状态（唤醒）。完成之后必须满足：`is_stopped == false`、`state.tracer == None`、tid 不在 `tracees` 中，且 `options/event` 回到默认值。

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
                    更新停止信号记录（sig 非 0 则 inject，否则 clear）
                    options = empty，event = None
                    is_stopped = false
            → wake_signalled_waker()                 （state 锁外）
        → tracees.remove(&tid)
```

#### 唤醒时机与锁顺序

- **必须在 state 锁外**：被唤醒的 tracee 醒来第一件事就是拿 `state` 锁
  （`do_ptrace_stop` 的收尾，`:632`），锁内 wake 会让它当场阻塞。
- **可以在 tracees 锁内**：waker 路径不碰 `tracees`，且与既有的
  `cleanup_exited_tracee`（`wait.rs:251-260`）模式一致，不会造成锁序反转。

#### 停止信号记录与线程信号队列

| 进入时的停止信号记录 | `sig = 0` | `sig != 0` |
|---|---|---|
| `Pending`（没 wait 过） | `clear()` 丢弃 | `inject()` 覆盖 |
| `Consumed`（wait 过） | `clear()` 丢弃 | `inject()` 覆盖 |

`clear()` 只处理停止信号记录中的那一个 stop 信号，线程信号队列（`sig_queues`）内的信号不受影响。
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

#### `detach_basic.c` 的测试设计

| 用例 | 断言 | 为什么这样测 |
|---|---|---|
| 正向 `DETACH(0)` | 子进程读 pipe 后回写一个字节；`GETREGS` 返回 `ESRCH`；子进程正常退出 | 只看 `waitpid(WNOHANG) == 0` 无法区分“正在运行”和“仍然停在 ptrace-stop” |
| 带信号 `DETACH(SIGUSR1)` | handler 写回的字节可读；随后 `waitpid(WNOHANG) == 0` | 证明注入送达，且原 SIGSTOP 没有被补送 |
| 运行中 `DETACH` | `ESRCH`，且表中仍保留该 tid | `CONT` 同步清除 `is_stopped`，不依赖调度 |
| 重复 `DETACH` | 第二次 `ESRCH` | 证明摘表成功 |

12/08 容器验证：`detach_basic` **35/35**，`attach_basic` 仍 **7/7**（`make run_kernel
ENABLE_REGRESSION_TEST=true`，guest `/test/process`）。

#### 实现中需要注意的四个问题

以下四个问题直接影响了 DETACH 的正确性。

1. 回调 `FnOnce(&TraceeState)` 的不可变借用让 `inject` 编译不过 → 改成 `&mut`
   （两个调用点都只读，不受影响）。
2. `check_ptrace_stopped` 需要 `MutexGuard`，不能“先单独检查、再调 detach”（TOCTOU）
   → 新增 `detach_tracer_stopped_with`，检查与复位在同一把锁里。
3. `options` 必须在回调**之后**复位：`clear_tracees` 的回调要读 `PTRACE_O_EXITKILL`
   （`:392-401`），先清就判不到了。
4. 不能用 `enqueue_signal` 代替 `inject`：`StopByPtrace` 只被 SIGKILL 打断
   （`signal/pause.rs:151-153`），而且停止信号记录中的 SIGSTOP 会被补送，tracee 会再次停止。

#### 局限

- tracer 仍必须是主线程（与 ATTACH 相同）；
- 没 `wait` 过就直接 DETACH 时，未读的 stop 信号被丢弃；这是否与 Linux 完全一致
  **尚未实测**（沙盒按“丢弃”建模），后续补实验；
- `options/event` 的复位对所有 detach 路径生效（tracer 退出、tracee 退出清理）；
  与 Linux `ptrace_unlink` 清 ptrace flags 的行为对齐，但本仓库未逐行核对；
- 未处理 group-stop 与 `SEIZE` 场景，相关工作留待后续。

### 4.3 GETREGSET / SETREGSET

#### 目标

GETREGSET 与 SETREGSET 通过 regset id 和 `struct iovec` 读写 tracee 的寄存器。其中，`addr` 是 regset id，`data` 指向 `struct iovec`（`iov_base` 是缓冲区，`iov_len` 是长度）。

当前实现支持 x86-64 的 `NT_PRSTATUS`（通用寄存器，216 字节）和两个 FPU 寄存器集合 `NT_FPREGSET`、`NT_X86_XSTATE`。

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

**结论**：`iov_len % 8 != 0 → EINVAL` 这一检查是必要的。最初曾认为 Linux 不要求对齐，后续实测推翻了这个判断。有效长度等于 `min(iov_len, regset 大小)`，长度为 0 时应当成功。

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

#### NT_FPREGSET / NT_X86_XSTATE（FPU 寄存器集合）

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

**状态层**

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

**FPU 部分的限制**

- XSTATE 的内容布局由 CPU 决定；SET 目前不做 `xstate_bv` 合法性校验
  （Linux 对非法状态可能返回 `EIO`）；
- FPREGSET 就是 XSAVE 区的前 512 字节（FXSAVE 兼容区）。

#### 代码阅读顺序

阅读时可以按照以下顺序进行：先看 `syscall/ptrace.rs` 的两个分支（GET/SET），对照本节前面的九步流程；再回到 `ptrace_get_regs` / `ptrace_set_regs`，理解快照的来源；然后查看 `arch/x86/ptrace.rs` 的 `CUserRegsStruct` 与 `from_regs`/`apply_to`，确认 27 个字段的顺序；最后修改 `experiments/regset_iovlen.c` 中的 `iov_len` 并运行，观察 errno 和写回值的变化。通过修改长度观察错误码和写回值，比单纯记忆规则更容易理解实现。

#### 寄存器集合整体的限制

- 只实现 x86-64；`NT_PRSTATUS` 与两个 FPU 寄存器集合，其它 regset 返回 `EINVAL`。
- iovec 的两个字段用两次 `read_val` 读取（而不是一次读 struct），
  是因为用户空间结构体对齐未知；行为等价。
- SETREGSET 的“值合法性”校验依赖 arch 层，和 Linux 的细节可能还有差异。

### 4.4 系统调用停（SYSCALL）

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

入口停发生在 `handle_syscall` 之前；此时 syscall 号还在 `rax`，`orig_syscall_ret` 刚被记下。出口停发生在 `handle_syscall` 之后；返回值已经在 `rax`，`orig_syscall_ret` 仍然是调用号。

只有 tracer 存在且 `state.is_tracing_syscall` 为真时才会停止（`PosixThread::ptrace_may_stop_on_syscall` 在 `ptrace/mod.rs:107`，转到 `TraceeStatus` 的 `:593-610`）。该标志由上次 `PTRACE_SYSCALL` 置上，由 `PTRACE_CONT` 清掉（`ptrace/mod.rs:827`）。如果在两次停之间被 `SIGKILL` 打断，则走 `do_ptrace_stop` 的 `Interrupted` 分支，不会出现第二次停。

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

`test/initramfs/src/regression/process/ptrace/ptrace.c:476` 中的 `ptrace_syscall_stop_wait_continue` 共 9 项，覆盖了完整的 syscall 停路径：`TRACEME → SIGSTOP → SETOPTIONS(TRACESYSGOOD) → SYSCALL → 等 SIGTRAP|0x80（entry）→ SYSCALL → 等 SIGTRAP|0x80（exit）→ CONT → 退出`。

整套 `./ptrace/ptrace` 包含 17 个用例、142 条断言，在 12/15 的容器验证中全部通过。需要说明的是，`PTRACE_GET_SYSCALL_INFO` 尚未实现；当前 GDB 和 strace 使用的是 `PTRACE_GETREGS(GETREGSET)` 与 `PTRACE_SYSCALL` 这条路径。

### 4.5 权限检查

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

> `detach_basic.c` 还覆盖：运行中 DETACH→`ESRCH`、重复 DETACH→`ESRCH`；
>两个文件开头用 `SKIP_TEST_IF(scope == 3)` 处理 Yama 的 NoAttach 配置。
>非祖先用例只在 scope=1 时执行（0/2 的语义不同），并且需要 root 来把两个子进程降到
>uid/gid 1000。

#### 限制与测试配置

非主线程 tracer 目前返回 `EOPNOTSUPP`。该限制已经由 `test/initramfs/src/regression/process/ptrace/negative.c` 中的非主线程 attach 用例覆盖；`ptrace/Makefile` 增加了 `-lpthread`，在 Asterinas guest 中 `test_negative` 为 24/24 通过。因此，它属于**已覆盖的限制**，而不是尚未测试的缺口。

`YamaScope::NoAttach` 一旦设置就不能降回（`yama.rs:88-99`），会污染同一进程后续的测试。测试只做跳过，不主动设置该值；这一限制不影响其他 scope 下的测试覆盖。

---

### 4.6 状态机不变量

> 目的：把“状态机不能出现的组合”写成 `debug_assert`。一旦有人改坏了某条迁移，
> debug 构建会在原地报错，而不是等 `wait` 返回奇怪的 errno 再回头查。

#### 不变量

| # | 不变量 | 靠什么保证 | 检查点 |
|---|---|---|---|
| I1 | `is_stopped` 为真时，`state.tracer` 必须仍然存在 | 只有看到 tracer 的线程才会停；detach 在清除 `is_stopped` 前断开关系 | `do_ptrace_stop` 清除 `is_stopped` 后、`wait`、`check_ptrace_stopped`、`detach_locked` 入口 |
| I2 | `is_stopped` 为真时，停止信号记录（`state.signal`）不能是 `Empty` | stop 先 `stop()` 再清除 `is_stopped`；resume/detach 在清除前处理停止信号记录 | 同上 |
| I3 | x86 上 `is_stopped` 为真时，`user_context` / `fs_base` / `gs_base` / `fpu_context` 必须都有快照 | `do_ptrace_stop` 先保存快照再清除 `is_stopped`，收尾时才 `take()` | 同上 |
| I4 | `tracer.tracees` 里有 tid ⇔ `tracee.state.tracer` 指向这个 tracer | `attach_to` 同时插表和 `set_tracer`；detach 同时断两边 | `attach_to` 插表后（摘表一侧不再断言，见下） |
| I5 | `is_stopped` 为假时，停止信号记录不能停留在 `Pending/Consumed`（只能是 `Empty` 或 `Injected`） | resume / `PTRACE_DETACH` 会 clear 或 inject；SIGKILL 打断会 clear | `resume` 清除 `is_stopped` 后、`detach_tracer_stopped_with`、`do_ptrace_stop` 的 Interrupted 分支 |

#### 为什么只断言这些瞬间

- **I1–I3 只在处于停止状态时断言**：`resume` / DETACH 会先清除 `is_stopped`，tracee 醒来后才在
  `do_ptrace_stop` 的收尾阶段 `take()` 走快照。中间那一小段“未停止但快照仍在”的状态是正常的，
  断言“未停止必须没有快照”会产生误报。
- **I5 不要求“未停止就必须是 `Empty`”**：带信号继续或分离时停止信号记录是 `Injected`，
  要等 tracee 醒来才被取走。因此允许 `Empty` 或 `Injected`，拒绝 `Pending/Consumed`。

#### 检查点（代码位置）

- `TraceeStatus::debug_assert_invariants`（`ptrace/mod.rs`）：I1–I3；调用在
  `do_ptrace_stop` 清除 `is_stopped` 后、`wait` 入口、`check_ptrace_stopped`（所有读取现场的入口都经过它）、
  `detach_locked` 入口。
- `TraceeStatus::debug_assert_running_invariants`：I5；调用在 `resume` 清除 `is_stopped` 后、
  `detach_tracer_stopped_with`、`do_ptrace_stop` 的 SIGKILL 打断分支。
- I4：`attach_to` 插表后断言 tracee 的 tracer 就是当前 tracer。
  **摘表一侧不做断言**：detach 释放 state 锁之后、摘表完成之前，
  别的 tracer 可能已经把同一个 tracee 重新 attach 上，这时“tracee 的 tracer 为空”
  会误报；改为只在“两端都持锁”的 attach 路径断言。
  （实现注意：`tracees.insert(tracee_tid, tracee_thread)` 之后不能再用原来的
  `tracee` 引用，断言里要从 map 里按 tid 取一次 tracee；否则编译器报 E0505。）
- `set_tracer` 成功后断言 Weak 还能升级（防止把已经退出的 tracer 写进去）。

#### 使用 `debug_assert!` 的原因

这些不变量属于系统内部约束，而不是用户输入。release 构建不应当为它们付出开销；
debug 构建（容器里的 `make kernel` 默认）会在第一次违反时就 panic，方便定位。
用户输入的错误仍然通过 `Errno::ESRCH / EPERM / EINVAL` 返回，不走断言。

#### 验证结果

12/15 在容器中的验证输出如下，当时 `negative` 为 16 项：

```
test_negative         summary: 16 tests passed, 0 tests failed
test_attach_basic     summary:  7 tests passed, 0 tests failed
test_detach_basic     summary: 35 tests passed, 0 tests failed
test_getregset_basic  summary: 25 tests passed, 0 tests failed
test_getregset_fpu    summary: 27 tests passed, 0 tests failed
```

12/20 增加非主线程 tracer 用例后，`negative` 为 24/24，其余测试结果保持不变。

#### 已知缺口

- 目前没有。`fpu_context` 的断言已随 FPU（#16）合入，I3 现在也要求它有快照；
  detach 时不要提前清（tracee 醒来要靠它恢复），约定见 §4.3 的 FPU 小节。

本节从 ATTACH 建立跟踪关系，到 DETACH 解除跟踪关系，再到寄存器集合、系统调用停、权限检查和状态机不变量，逐项说明了 ptrace 的关键实现。这些实现的共同点是：状态迁移必须遵守同一套锁顺序和错误码约定，跨进程数据必须经过安全抽象，用户输入不能依赖断言，而内部状态则通过调试断言尽早暴露不一致。下面讨论这些实现所依赖的 Rust 与 OSTD 安全边界。

## 5. Rust / OSTD 安全论证

本节讨论 ptrace 的跨进程访问为什么可以在星绽的 framekernel 中保持安全。ptrace 需要访问用户指定的地址，并可能读写另一个进程的内存；如果处理不当，这类访问很容易退化为裸指针操作。下面从内核侧的 `unsafe` 约束、用户地址访问接口、可信计算基（TCB）的变化以及错误输入的处理四个方面加以说明。

### 5.1 内核侧不引入 `unsafe`

`kernel/core/src/lib.rs:8` 声明了 `#![deny(unsafe_code)]`。对当前实现进行检查：

```bash
grep -rnE '\bunsafe[[:space:]]*\{|\bunsafe[[:space:]]+fn' kernel/ --include=*.rs | wc -l
# 0
```

源码注释中出现的“unsafe”字样不计入统计；`kernel/` 内没有 unsafe 块或 unsafe fn。ptrace 的实现代码只使用安全 API，没有绕过这一约束。

### 5.2 用户地址访问通过 `VmIo`

公共地址读写（iovec、regs 等）由 `CurrentUserSpace` 完成（`kernel/core/src/context.rs:43`；`Context::user_space()` 在 `:35`；`:224` 实现 `VmIo`）。tracee 的任意地址则通过 `Vmar::read_alien` / `write_alien`（`kernel/core/src/vm/vmar/vmar_impls/access_alien.rs:30/55`）访问；入口 `peek_data` / `poke_data`（`ptrace/mod.rs:936/955`）只构造 `VmReader` / `VmWriter`，失败时返回 `EIO`（`:951`、`:970`）。地址合法性由 `Vmar` / `VmSpace` 检查，ptrace 代码不直接解引用用户地址；`VmIo` trait 定义在 `ostd/src/mm/io/mod.rs:70`。

### 5.3 可信计算基没有扩大

`unsafe` 仍然只存在于 `ostd/`。本项目的 ptrace 改动只落在 `kernel/core/`，没有向 `ostd/` 增加 ptrace 专用的 `unsafe`（`git log --since=2026-11-28 -- ostd` 为空）。状态层使用的也都是安全 API：`Arc` / `Weak`、`Mutex`、`AtomicBool`、`UserContext`、`FpuContext` 和 `VmIo`。因此，ptrace 的加入没有扩大可信计算基。

### 5.4 用户输入不通过 panic 处理

长度、地址、请求类型等用户输入都通过错误码返回。例如，`iov_len % 8 != 0` 返回 `EINVAL`（`syscall/ptrace.rs:145`、`:224`）；有效长度取 `min(iov_len, regset_size)`；未知 regset 返回 `EINVAL`；未知 request 返回 `EIO`（`:33-34`）；无效 options 返回 `EINVAL`（`:315`）。内存读写失败返回 `EIO`（`ptrace/mod.rs:951`、`:970`）；不在 tracee 表中或 tracee 未停时返回 `ESRCH`；权限不通过返回 `EPERM`。

只有内部状态不变量（I1–I5，见 §4.6）使用 `debug_assert`。这些断言检查的是内核自身维护的状态，不处理用户输入；用户输入的错误不会走到这些断言上。

### 5.5 负向测试覆盖与范围外事项

负向测试已经覆盖 self-attach、重复 attach、未跟踪进程的 GETREGS/DETACH、非 tracer 操作，以及 12/20 新增的非主线程 tracer 用例，`negative` 为 24/24；非祖先 EPERM 用例为 7/7（见 §4.5）。随机地址和长度的系统级 fuzz 尚未开展；`PTRACE_GET_SYSCALL_INFO`、SEIZE/INTERRUPT、clone 家族事件和硬件观察点也不在本次范围内，具体边界见第 9 节。

综上，ptrace 对用户地址的访问始终经过 OSTD 的安全抽象，内核侧没有引入新的 `unsafe`，可信计算基没有扩大；对错误输入则通过错误码返回，只有内部不变量使用调试断言。

---

## 6. 测试与一致性

### 6.1 回归测试

x86_64 的基线测试包含 24 个 ptrace 用例。在此基础上，本作品新增了 ATTACH、DETACH、GETREGSET/SETREGSET、非主线程 tracer 和安全负向等测试。回归测试通过以下命令运行：

```bash
make run_kernel AUTO_TEST=regression
```

运行结果记录在 `qemu.log` 中。12/21 的最终验证中，全量回归输出 `All regression tests passed.`。

### 6.2 kselftest 的部分通过及其原因

`x86:ptrace_syscall_64` 在本项目的 kselftest 构建中没有被编译出来，因此无法完成“解除屏蔽”的验证。原因在于，Linux v6.18 的 `tools/testing/selftests/x86/Makefile` 将 `ptrace_syscall` 放在 `TARGETS_C_32BIT_NEEDED` 中，只有 `CAN_BUILD_I386` 和 `CAN_BUILD_X86_64` 同时为 1 时才加入 64 位列表；而 Nix 的 kselftest-6.18 构建中没有任何 `_32` 测试（24 个 x86 条目，`_32` 计数为 0），所以 `ptrace_syscall_32` / `ptrace_syscall_64` 都不在 `kselftest-list.txt` 中。使用 selector 运行时会得到：

```text
Error: unknown kselftest test: x86:ptrace_syscall_64
```

另外，`x86/ptrace_syscall.c` 的 `main()` 一开始就执行 `test_sys32_regs(do_full_int80)`（int 0x80）；星绽不支持 32 位兼容，只支持使用 `syscall` 指令的 64 位应用，因此即使该测试被编译出来，也无法通过。

本作品用另一组测试补充这部分证据：`test/initramfs/src/regression/process/ptrace/ptrace.c` 中的 `test_ptrace_syscall_stop_wait_continue`（9/9）覆盖了 `PTRACE_SYSCALL` 的入口/出口以及 `PTRACE_O_TRACESYSGOOD`；整个 `ptrace` 测试二进制包含 17 个用例、142 条断言，全部通过。同 blocklist 中的 `x86:single_step_syscall_64` 虽然能够编译，但实测为 0/1，不能作为替代证据。

复现命令如下：

```bash
CONFORMANCE_TEST_SELECTOR=x86:ptrace_syscall_64 \
  make run_kernel AUTO_TEST=conformance CONFORMANCE_TEST_SUITE=kselftest
```

其结果为 `Error: unknown kselftest test: x86:ptrace_syscall_64`。上游依据见 [x86/Makefile (v6.18)](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/tools/testing/selftests/x86/Makefile?h=v6.18) 与 [x86/ptrace_syscall.c (v6.18)](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/tools/testing/selftests/x86/ptrace_syscall.c?h=v6.18)。

### 6.3 与 Linux 的差分

实验程序为 `test/initramfs/src/regression/process/ptrace/diff_matrix.c`。同一段 C 程序分别在 Linux 对照组（Docker 容器，宿主机 WSL2）和 Asterinas（QEMU）中运行，比较 `{request, ret, errno, wait status}`。原始输出与环境见 `docs/team/experiments/diff_matrix.md`。

| 场景 | 输入 | Linux | 星绽 | 是否一致 |
|---|---|---|---|---|
| A attach 自己 | `PTRACE_ATTACH(getpid())` | ret=-1, errno=1 (EPERM) | ret=-1, errno=1 (EPERM) | 一致 |
| B 重复 attach 已跟踪进程 | 同一 tracer 第二次 attach | 第一次 ret=0；第二次 ret=-1, errno=1 (EPERM) | 第一次 ret=0；第二次 ret=-1, errno=1 (EPERM) | 一致 |
| C attach 不存在的 tid | 已退出子进程的 pid | ret=-1, errno=3 (ESRCH) | ret=-1, errno=3 (ESRCH) | 一致 |
| D detach 未被跟踪进程 | 未 attach 的 pause 子进程 | ret=-1, errno=3 (ESRCH) | ret=-1, errno=3 (ESRCH) | 一致 |
| E GETREGSET `iov_len=100` | `NT_PRSTATUS` | ret=-1, errno=22 (EINVAL)，iov_len 保持 100 | ret=-1, errno=22 (EINVAL)，iov_len 保持 100 | 一致 |
| E GETREGSET `iov_len=8` | `NT_PRSTATUS` | ret=0，iov_len 写回 8 | ret=0，iov_len 写回 8 | 一致 |
| E GETREGSET `iov_len=104` | `NT_PRSTATUS` | ret=0，iov_len 写回 104 | ret=0，iov_len 写回 104 | 一致 |

上述 7 个对比点在 Linux 与星绽上的返回值、errno 和 iov_len 全部一致，没有发现真正的 bug、已知差异或语义取舍。

需要说明的是，Linux 实测 `NT_PRSTATUS` 在 `iov_len=100` 时返回 `EINVAL`，说明它仍然要求 `iov_len` 为 8 字节的倍数。这与常见 man page 中“Linux 不做对齐要求、100 会成功”的描述不一致；差分文档以真实 Linux 输出为准，因此星绽保留 `iov_len % 8` 的对齐检查是正确的。

差分测试同时也验证了已有的回归用例：`attach_basic` 7/7 通过，`detach_basic` 35/35 通过，未发现回归。

### 6.4 与类似项目的对比

| 项目 | ptrace 覆盖 | 内存安全 | 权限模型 | 与本项目差异 |
|---|---|---|---|---|
| **Linux 6.x** | 完整 | C，unsafe | capability + Yama | 语义基线；本作品只覆盖 GDB/strace 所需子集 |
| **gVisor** | 部分（用户态内核） | Go | 自有 | 其 ptrace 测试可作为 ABI 参考 |
| **星绽 0.19.0 基线** | 16 个 request | Rust safe kernel | capability + Yama | 缺少 ATTACH、GETREGSET 等 |
| **本项目** | GDB/strace 所需最小集合 | Rust safe kernel + 类型安全用户态调试库 | 复用 capability + Yama，并配有负向测试 | 见第 8 节 |

与 Linux 相比，本作品的覆盖范围有意收窄，但保留了 GDB、strace 所需的请求集合；与 gVisor 这类用户态内核相比，本作品在 Rust safe kernel 的边界内复用现有安全门，并把类型状态的约束引入用户态调试库。类型状态调试库已经接入真实 ptrace 调用，其范围和限制见 §8.1。

### 6.5 小结

本节给出了三类证据：回归测试证明主要请求路径可以重复运行；kselftest 部分通过并说明了无法编译的原因，同时以原生 syscall-stop 用例补充；与 Linux 的差分测试则在 7 个对比点上得到一致结果。这些结果共同支撑了第 3、4 节的设计。

---

## 7. 性能

性能测试使用 `test/initramfs/src/regression/process/ptrace/perf_bench.c`，数据来源为 `docs/team/experiments/perf.md`。计时统一使用 `clock_gettime(CLOCK_MONOTONIC)`。Linux 每个指标运行 3 次取中位数；Asterinas 在 QEMU 中因模拟开销较大，样本数下调且只运行 1 次。

### 7.1 测试环境

- **Linux 对照组**：Docker 容器（`osdk-dev` 镜像），宿主机 WSL2；`uname -a` 为 `Linux pp 6.18.58.1-microsoft-standard-WSL2 ... x86_64 x86_64 x86_64 GNU/Linux`；CPU 为 13th Gen Intel(R) Core(TM) i9-13980HX，32 CPUs；`yama ptrace_scope=1`。
- **Asterinas（QEMU）**：`make run_kernel ENABLE_REGRESSION_TEST=true`；QEMU x86_64 guest。

### 7.2 指标与结果

| 指标 | 方法 | 星绽（QEMU） | Linux | 说明 |
|---|---|---|---|---|
| attach 延迟 | `clock_gettime` 包裹 `PTRACE_ATTACH` + `waitpid`，再 kill 清理 | 46.6 µs（N=10，运行 1 次） | 22.5 µs（N=100，运行 3 次取中位数） | Linux 3 次范围 20.4–24.1 µs；受调度影响，注明环境；QEMU 样本下调 |
| stop→cont 往返 | tracee `raise(SIGSTOP)`，父进程 `PTRACE_CONT` + `waitpid` 计时 | 24.9 µs（N=50，运行 1 次） | 30.0 µs（N=500，运行 3 次取中位数） | Linux 3 次范围 29.7–32.4 µs |
| 每次 syscall 跟踪开销 | `PTRACE_SYSCALL` 跟踪 N 次 `getpid`，对比无 tracer 基线；每次 syscall 有 entry+exit 两次 stop | 41.4 µs/syscall（20.7 µs/stop；N=200，运行 1 次） | 57.5 µs/syscall（28.8 µs/stop；N=2000，运行 3 次取中位数） | Linux 3 次范围 55.8–60.3 µs/syscall |

### 7.3 结果分析

Linux 三次运行的波动如下：attach 中位数 22.5 µs（20.4–24.1 µs），stop→cont 中位数 30.0 µs（29.7–32.4 µs），`PTRACE_SYSCALL` 中位数 57.5 µs/syscall（55.8–60.3 µs/syscall）。把 12/20 与 12/21 两次 QEMU 单次结果合并，attach 范围为 46.6–74.2 µs，stop→cont 为 24.9–63.6 µs，`PTRACE_SYSCALL` 为 41.4–88.9 µs/syscall；该范围只说明 QEMU 单次采样的波动。

Asterinas QEMU 只测了 1 次且样本较少（10/50/200），结果分别为 46.6 µs、24.9 µs、41.4 µs/syscall。与 Linux 相比处于同一数量级，但环境和样本数不同，绝对值仅作参考。

12/21 的复核使用同一命令 `perf_bench 10 50 200`，得到 attach+wait 74.2 µs、stop→cont 63.6 µs、syscall 88.9 µs/syscall。与上表的单次值存在差异，进一步说明 QEMU 小样本单次采样波动明显；两组结果仍处于同一数量级，绝对值不宜作为严格结论。

复现命令为：Linux `/tmp/perf_bench 100 500 2000`（运行 3 次）；Asterinas guest `/test/process/ptrace/perf_bench 10 50 200`。

### 7.4 小结

性能数据表明，在 QEMU 环境下，attach、stop→cont 和逐 syscall 跟踪的额外开销均处于微秒量级；Linux 对照结果与星绽结果在同一数量级。由于 QEMU 的样本较小，且单次采样存在明显波动，这些数据只能用于说明数量级，不能替代大规模、多轮次的基准测试。

---

## 8. 创新点

本作品的创新点主要集中在三个方面：用户态类型状态约束、与 Linux 的行为一致性验证，以及工具链上的探索。下面按“主张、机制、证据、局限”说明每一项。

### 8.1 类型状态化的调试会话（A-lite）

**主张**：把 attach/detach 协议编码进 Rust 类型，使“detach 后误用”在编译期不可表达。

**机制**：用户态 `ptrace-rs`（`tools/ptrace-rs`）以 `DebugSession<Attached>`、`DebugSession<Waiting>`、`DebugSession<Detached>` 表示会话阶段，其中 `detach(self)` 消耗 `self`；库通过真实的 `PTRACE_ATTACH`、`waitpid`、`PTRACE_GETREGS`、`PTRACE_SINGLESTEP`、`PTRACE_CONT` 与 `PTRACE_DETACH` 操作系统调用。内核侧则在 stop、resume、detach 路径上加入状态不变量断言。

**证据**：在开发容器中执行 `cargo test`，两个真实子进程测试分别覆盖 attach→wait→read_regs→single_step→detach 和 attach→wait→continue_→detach，并打印真实 PID 与非零 RIP；两个 `compile_fail` doctest 与两个 `trybuild` UI 负例分别验证 `Attached` 与 `Detached` 不能调用 `read_regs`。测试结果为 2 个单元测试通过、2 个 doctest 通过，另有 2 个 trybuild 负例通过。详见 `docs/team/experiments/ptrace_rs.md`。

**局限**：A-lite 只面向 x86-64 Linux 用户态，覆盖 attach、wait、寄存器读取、单步、continue 与 detach；不覆盖 SEIZE、INTERRUPT、clone 事件、硬件观察点、信号传递和 32 位用户态。负例由 `compile_fail` doctest 与 `trybuild` UI 测试共同提供。内核侧不重写原有结构，只保留断言。

### 8.2 与 Linux 的差分一致性

**主张**：同一份 C 测试在 Linux 与星绽上运行，逐项比较返回值、errno 和 `iov_len`，以判断语义是否一致。

**机制**：测试输出规范化后，按 `{request, ret, errno, wait status}` 逐项比较。

**证据**：§6.3 的差分矩阵显示，7 个对比点上的结果全部一致；其中还纠正了此前对 `iov_len` 对齐要求的错误认知。

**局限**：测试覆盖的是 GDB/strace 所需的主要行为，尚未覆盖全部 ptrace 请求和所有边界组合。

### 8.3 工具链闭环

**主张**：内核提供的 ptrace 接口不仅应当让现有的 GDB、strace 工作，也应当足以支撑一个自研的用户态 tracer；该 tracer 输出 strace 兼容格式的日志，再交给仓库已有的 `sctrace` 做离线规则检查，从而形成“内核 ptrace → 自研 tracer → 兼容性判定”的闭环。

**机制**：guest 中的 `tracee_openat` 循环调用 `openat("/etc/hosts")`，随后读取、零长度写入并关闭该文件描述符，不创建子进程；`ptrace_tracer` 通过 `PTRACE_ATTACH` 建立跟踪，设置 `PTRACE_O_TRACESYSGOOD`，使用 `PTRACE_SYSCALL` 在系统调用入口/出口停止，通过 `PTRACE_GETREGS` 和 `PTRACE_PEEKDATA` 读取 syscall 号、参数和返回 fd，然后以 strace 格式输出。默认输出 `openat`；使用 `-a` 时同时输出 `read`、`write` 与 `close`。

```text
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
```

使用 `-a` 时还可得到：

```text
read(3, 0x7ffffff2ccd0, 64) = 21
write(2, 0x7ffffff2ccd0, 0) = 0
close(3) = 0
```

在宿主机上，`sctrace` 使用 `open_and_openat.scml` 对默认日志做离线分析：

```bash
# 默认 openat 日志
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml --input /tmp/tracer.log

# 使用 -a 时，同时提供 fully_covered.scml
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/fully_covered.scml \
  --input /tmp/tracer_all.log
```

**证据**：上述默认路径和 `-a` 路径均已在 guest 内运行；默认模式输出真实的 `openat` 记录，`-a` 模式输出 `openat`、`read`、`write`、`close` 记录；两者分别由 `sctrace` 以返回码 0 处理。源码、运行方法和限制见 `docs/team/experiments/toolchain_loop.md`。

**局限**：当前实现只跟踪单个进程，默认解析 `openat`，`-a` 只增加 `read`、`write` 与 `close`；不跟随 fork/clone，也不支持 SEIZE/INTERRUPT、硬件观察点或全部系统调用。它是演示“工具链能闭合”的最小实现，不是 strace 的替代品。

### 8.4 小结

本作品的创新并不是简单增加请求数量，而是把“类型状态约束”“与 Linux 的差分验证”“真实 GDB/strace 验收”和“工具链闭环”结合起来。其中，真实工具验收、差分验证和工具链闭环已经有可复现证据，类型状态调试库也已接入真实调用。

---

## 9. 局限与未来工作

本作品围绕 GDB、strace 所需的最小 ptrace 集合展开，因此一些接口和边界情形尚未覆盖。主要限制如下。

- 尚未实现 `PTRACE_SEIZE`、`PTRACE_INTERRUPT`、`PTRACE_LISTEN`、`SYSEMU`、`GETFPXREGS`、clone 家族事件、硬件观察点（DR）以及 `PTRACE_GET_SYSCALL_INFO`。
- 尚未实现 `PTRACE_GETSIGMASK` 和 `PTRACE_SETSIGMASK`。
- `NT_X86_XSTATE` 的支持还不完整，`SETREGSET` 目前没有对 `xstate_bv` 做完整的合法性校验。
- 不支持 32 位用户态，只支持使用 `syscall` 指令的 64 位应用。
- 性能数据只在 QEMU + KVM 环境下测过，尚未覆盖物理机；QEMU 样本数少，单次采样波动明显。
- A-lite 仅面向 x86-64 Linux，覆盖 attach、wait、寄存器读取、单步、continue 与 detach；尚未覆盖 SEIZE、INTERRUPT、clone 事件、硬件观察点、信号传递和 32 位用户态。
- 工具链闭环的演示 tracer 只支持单进程，默认解析 `openat`，`-a` 仅增加 `read`、`write`、`close`；不跟随 fork/clone，也不是完整的 strace。

后续工作可以沿着三个方向展开。其一，补齐 SEIZE/INTERRUPT、GET_SYSCALL_INFO、信号掩码和 FPU 状态校验等接口，使 ptrace 的覆盖范围更完整。其二，把 `is_stopped` 与 `TraceeState` 合并成单一状态枚举，进一步减少状态之间的隐含耦合。其三，在 OSTD 中补充调试寄存器（DR）的保存与恢复，为硬件观察点提供基础；同时扩展 A-lite 的状态约束与接口覆盖。

---

## 10. 复现步骤

以下步骤在开发容器中执行，已用于本作品的构建和回归验证。

```bash
# 1. 进入开发容器
docker run -it --privileged --network=host -v /dev:/dev \
  -v $(pwd):/root/asterinas \
  asterinas/dev:0.19.0-20261012

# 2. 构建
cd /root/asterinas
make kernel ENABLE_REGRESSION_TEST=true

# 3. 全量回归
make run_kernel AUTO_TEST=regression
# 期望输出：All regression tests passed.

# 4. GDB 演示（guest 内）
/bin/demo &
gdb -q -p <PID>
# 在 GDB 中执行：break bump; continue; info registers rip rsp; x/4i $rip; stepi; detach; quit

# 5. strace 演示
strace -e trace=openat -o /tmp/trace.log /bin/cat /etc/hosts
grep -m1 'openat.*"/etc/hosts"' /tmp/trace.log

# 6. A-lite 类型状态测试
cd tools/ptrace-rs && cargo test
# 当前期望：两个真实子进程正例通过；两个 compile_fail doctest 通过

# 7. guest 内帮助
ptrace-help --all

# 8. 工具链闭环（guest 内）
/test/process/ptrace/toolchain_demo.sh
# 输出包含 openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3

# 9. 宿主机 sctrace（把 guest 的 /tmp/tracer.log 拷到宿主机后）
sctrace book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/tracer.log
```

复现过程中，如果全量回归在 exfat 挂载处返回 `EINVAL`，应先检查生成物 `test/initramfs/build/exfat.img` 是否为有效的 exFAT 镜像；该文件是构建生成的测试数据镜像，不属于内核源码。当前验证中，重新生成该镜像后全量回归可以通过。

以上步骤覆盖了构建、全量回归、GDB/strace 演示、A-lite 测试、guest 内帮助和工具链闭环。工具链细节见 `docs/team/experiments/toolchain_loop.md`，设计说明见本文前面的各节。

---

## 11. AI 工具使用说明

本作品在开发过程中使用 DSH（DeepSeek Harness）和 GPT（OpenAI ChatGPT）作为辅助工具。P1 主要使用 DSH 进行源码检索、上下文确认、方案可行性讨论、代码逻辑检查与测试回环分析；P2、P3 主要使用 GPT 辅助接口理解、实验设计、工具链分析与文档检查。

AI 工具的作用限于提供问题清单、语义解释候选、检查清单和文档结构建议。最终采用的设计、内核代码、测试程序、实验数据和文档均由团队成员在小组讨论、源码核对及实际验证之后确认；AI 输出不作为最终实验证据。

典型交互场景包括：项目范围与职责划分、ATTACH 状态确认、权限与负向测试、GETREGSET/FPU 布局、GDB/strace 停止语义、锁顺序检查、差分与性能实验、A-lite 类型状态、工具链分析和全量回归排障。各场景的询问重点、AI 帮助、团队决策与验证证据见 [docs/ai-usage.md](ai-usage.md)。
