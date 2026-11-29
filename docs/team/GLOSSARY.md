# 类型名词表（GLOSSARY）

> 目的：**不背名字，背“角色 + 位置 + 形状”**；名字本身靠 IDE 和 `rg` 查。
> 用法：每读一个函数，把新名字加一行；每周遮住“一句话”列自测一次。
> 配套：[P1_GUIDE.md](P1_GUIDE.md) ｜ [CODE_TOUR_02_SIMPLE.md](CODE_TOUR_02_SIMPLE.md)

---

## 0. 先记“名字的形状”

| 后缀 / 前缀 | 通常是什么 | 例子 |
|---|---|---|
| `*Status` | 某个对象的**当前状态** | `TraceeStatus` |
| `*State` | 被锁保护的**数据** | `TraceeState` |
| `*Options` | bitflags | `PtraceOptions` |
| `*Event` | 事件枚举 | `PtraceEvent` |
| `*Request` | 请求枚举 | `PtraceContRequest` |
| `*Result` | 结果枚举 | `PtraceStopResult` |
| `*Guard` | 锁守卫 | `MutexGuard` |
| `As*` | 转换 trait | `AsPosixThread` |
| `*Ext` | 扩展 trait | `TimeoutExt` |
| `arch_*` | 架构相关模块/别名 | `arch_ptrace` |

> 记住这张表，比记住 50 个具体名字有用。

---

## 1. P1 必须“会拼写”的（A 级）

| 名字 | 一句话 | 在哪 | 级别 |
|---|---|---|---|
| `Arc<T>` | 多所有者共享指针 | `alloc::sync` | A |
| `Weak<T>` | 不增加引用计数的弱引用 | `alloc::sync` | A |
| `Mutex<T>` | 互斥锁 | `ostd::sync` / prelude | A |
| `Once<T>` | 懒初始化 | `ostd::sync` / prelude | A |
| `Result<T>` / `Errno` | 错误返回 | `crate::prelude` / `crate::error` | A |
| `Context` | 当前线程的上下文（process/thread/posix/thread_local） | `thread/task.rs` | A |
| `Thread` | 任务/线程对象 | `thread` | A |
| `PosixThread` | POSIX 线程状态（tid、凭证、tracee 状态） | `process/posix_thread` | A |
| `Process` | 进程/资源容器 | `process` | A |
| `Tid` | 线程 ID | `thread` | A |
| `TraceeStatus` | 每个线程的“被调试状态”（灯 + 笔记本） | `ptrace/mod.rs:343` | A |
| `TraceeState` | 笔记本里的数据（tracer/signal/event/寄存器） | `ptrace/mod.rs:761` | A |
| `is_stopped` | 门口灯（`AtomicBool`） | `TraceeStatus` 字段 | A |
| `attach_to` | 建立 tracer/tracee 关系 | `ptrace/mod.rs:267` | A |
| `check_alien_access_from` | 权限门 | `alien_access.rs:15` | A |
| `enqueue_signal` | 投递信号 | `posix_thread/mod.rs:261` | A |
| `SIGSTOP` / `SIGTRAP` | 暂停/陷阱信号 | `signal/constants.rs` | A |
| `SyscallReturn` | syscall 返回值 | `syscall` | A |

---

## 2. 看到要“认得”的（B 级）

| 名字 | 一句话 | 在哪 | 级别 |
|---|---|---|---|
| `StopDeliverySignal` | stop 信号的四态机（Pending/Consumed/Injected/Empty） | `ptrace/util.rs:50` | B |
| `PtraceOptions` | `PTRACE_O_*` bitflags | `ptrace/util.rs:128` | B |
| `PtraceEvent` | fork/vfork/clone/exec/exit 事件 | `ptrace/util.rs:151` | B |
| `PtraceContRequest` | CONT / SINGLESTEP / SYSCALL | `ptrace/util.rs:18` | B |
| `PtraceWaitStatus` | wait4/waitid 的状态编码 | `ptrace/util.rs:208` | B |
| `PtraceStopResult` | stop 的结果（Continued/Interrupted/NotTraced） | `ptrace/util.rs:37` | B |
| `UserContext` | 用户寄存器快照 | `ostd/arch/x86/cpu/context` | B |
| `Waiter` / `Waker` | 睡觉 / 叫醒 | `ostd/src/sync/wait.rs` | B |
| `VmIo` / `VmReader` / `VmWriter` | 安全读写用户内存 | `ostd::mm` | B |
| `AlienAccessMode` | 权限检查模式（Attach/Read × Real/Fs creds） | `alien_access.rs:44` | B |
| `DequeuedSignal` | 从队列里取出的信号 | `signal` | B |
| `MutexGuard` | 锁守卫，drop 时释放 | `ostd::sync` | B |
| `PauseReason` | 为什么睡（Sleep/StopBySignal/StopByPtrace） | `signal/pause.rs` | B |

---

## 3. 知道“存在”就行（C 级，用到再查）

| 名字 | 一句话 | 在哪 |
|---|---|---|
| `CUserRegsStruct` | Linux `user_regs_struct` 的 216 字节镜像 | `arch/x86/ptrace.rs:27` |
| `RegRule` / `Policy` | 寄存器读写与校验规则 | `arch/x86/ptrace.rs:290` |
| `FsBase` / `GsBase` | x86 段基址 | `ostd/arch/x86/cpu/context` |
| `arch_ptrace` | `crate::arch::ptrace` 的别名 | `syscall/ptrace.rs:7` |
| `Pod` | Plain Old Data（可按字节复制） | `ostd` |
| `TimeoutExt` | 超时扩展 trait | `process/signal/pause.rs` |

---

## 4. 怎么“记”才不痛苦

### 4.1 只背“你会亲手写”的

- A 级 ~18 个，是你这周每天会打的；
- B 级看到能认出来就行；
- C 级**不要背**，用的时候 `rg` 查。

### 4.2 用“角色”记，不用“拼写”记

比如 `TraceeStatus`：

- 角色：每个线程的“被调试状态”；
- 形状：`AtomicBool` + `Mutex<TraceeState>`；
- 位置：`ptrace/mod.rs:343`；
- 拼写：`Tracee` + `Status`，读代码时自然记住。

### 4.3 让工具替你记

| 工具 | 用法 |
|---|---|
| rust-analyzer（VS Code） | 悬停看类型；`F12` 跳定义；`Shift+F12` 找引用 |
| `rg` | `rg "struct TraceeStatus"`、`rg "enum PtraceEvent"` |
| `cargo doc` | `make docs` 生成本地文档 |
| 本表 | 新名字加一行，写“一句话” |

### 4.4 每周 10 分钟“遮住自测”

- 遮住“一句话”列，看名字说角色；
- 说不出来的，标红，下周再测；
- 不要用 Anki 背 100 个你半年不写的名字。

### 4.5 关键心态

> 真实工程师**每天都在查名字**。  
> 你要练的是“**看到名字能猜角色、能定位、能查**”，不是“默写 API”。

---

## 5. 本周只练这 10 个（P1-1 够用）

1. `Thread`
2. `PosixThread`
3. `Tid`
4. `Arc` / `Weak`
5. `Mutex`
6. `Once`
7. `Result` / `Errno`
8. `Context`
9. `TraceeStatus` / `TraceeState`
10. `check_alien_access_from` / `attach_to` / `enqueue_signal`

> 一周后你会发现：不是“背下来了”，而是“**用熟了**”。
