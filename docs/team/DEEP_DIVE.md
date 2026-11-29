# 六个深入问题：当前设计 + 代码锚点 + 追问清单

> 用途：新开一个追问/新会话时，把本文件贴给 AI，或让它读这个路径。
> 项目：星绽（Asterinas）ptrace；你是 **P1（内核主干）**；目标 12/20 前完成。
> 约束：`kernel/` 不能写 `unsafe`；不改测试/blocklist；先绿再秀。
> 代码基线：`kernel/core/src/syscall/ptrace.rs`、
> `kernel/core/src/process/posix_thread/ptrace/{mod,util}.rs`、
> `kernel/core/src/arch/x86/ptrace.rs`。

---

## 0. 给新会话的上下文提示词（复制这段）

```text
我在做星绽（Asterinas）ptrace 项目，角色 P1（内核主干）。
目标：12/20 前补齐 ATTACH/DETACH/GETREGSET 等，让 GDB/strace 可用。
关键文件：
- kernel/core/src/syscall/ptrace.rs（请求分发）
- kernel/core/src/process/posix_thread/ptrace/mod.rs（状态机 stop/resume/attach）
- kernel/core/src/process/posix_thread/ptrace/util.rs（options/event/wait 编码）
- kernel/core/src/arch/x86/ptrace.rs（寄存器 ABI）
约束：kernel/ 不能 unsafe；不改测试/blocklist；先绿再秀。
请当教练：先问我思路，再伪代码，最后关键片段（≤20 行）；
结论标 file:line；不确定就写“不确定”，不要编 API。

这次只深入讨论 docs/team/DEEP_DIVE.md 里的第 N 个问题：<标题>。
请不要一次讲完六个，只讲这一个，并先问我 3 个问题确认我理解到哪。
```

---

## 0.5 GDB vs strace（先分清，两者不是调用关系）

| 维度 | GDB | strace |
|---|---|---|
| 目的 | 控制流：断点、单步、变量、调用栈 | 系统调用：序列、参数、返回值 |
| 关键 request | `ATTACH`、`GETREGS(ET)`、`POKEDATA`、`SINGLESTEP`、`CONT`、`DETACH` | `TRACEME`/`SEIZE`、`SETOPTIONS`、`SYSCALL`、`GETREGS(ET)`、`PEEKDATA`、`DETACH` |
| 停在哪 | 断点/单步/信号 | syscall 入口/出口 |
| 输出 | 源码、寄存器、栈 | 一行一个 syscall |
| 关系 | **都是 ptrace 客户端**，互不调用 | 同上 |

> “GDB 调用 strace”是误解。你可以用 `strace gdb` 去跟踪 GDB 自己的 syscall，
> 但那是“strace 跟踪 GDB”，不是“GDB 调用 strace”。

---

## 1. 为什么 Linux 用 `SIGSTOP` 让 tracee 停，而不是直接改一个“停止”标志？

### 当前设计

- Linux `ptrace_attach()` 最后给 tracee 发 `SIGSTOP`（内核产生，`SEND_SIG_PRIV`）；
- tracee 走信号投递路径，进入 **signal-delivery-stop**；
- tracer 的 `waitpid` 看到 `WIFSTOPPED && WSTOPSIG == SIGSTOP`。
- 星绽要实现的 `PTRACE_ATTACH` 也应走：`enqueue_signal(SIGSTOP)` →
  `ptrace_stop` → `do_ptrace_stop` 阻塞 → tracer `wait`。

### 为什么

1. 复用现成的信号/等待机制，不用新增调度状态；
2. `SIGSTOP` 不可忽略、不可捕获，语义正好；
3. 能打断阻塞中的 tracee（`read`/`pause`）；
4. 对用户态统一：只需 `waitpid` + `WSTOPSIG`；
5. `GETSIGINFO` 能看到 `siginfo`。

### 代码锚点

- `kernel/core/src/syscall/ptrace.rs:148` `do_ptrace_attach`
- `kernel/core/src/process/posix_thread/ptrace/mod.rs:471` `do_ptrace_stop`
- `kernel/core/src/process/signal/mod.rs:90` `ptrace_stop` 调用点
- `kernel/core/src/process/wait.rs:243` `wait_ptrace_stopped`

### 实测（Linux 6.6，2026-11-28）

用 `docs/team/experiments/attach_siginfo.c` 跑出来：

```
WIFSTOPPED=1 WSTOPSIG=19 (Stopped (signal))
si_signo=19 si_code=128 si_pid=0 si_uid=0
```

- `19` = `SIGSTOP`
- `128` = `SI_KERNEL`
- `si_pid = 0`、`si_uid = 0`

**结论**：星绽里 ATTACH 必须用 `KernelSignal::new(SIGSTOP)`（`SI_KERNEL`），
不能用 `UserSignal`（会变成 `SI_USER` + tracer 的 pid）。

代码锚点：`kernel/core/src/process/signal/signals/kernel.rs:22-24`。

### 代价/风险

- `ATTACH` 异步：只发信号，不等停；
- 与 tracee 自己的信号处理/group-stop 纠缠；
- 不可中断睡眠会延迟停止；
- Linux 后来加 `PTRACE_SEIZE`（3.4）解耦 attach 与 stop，`INTERRUPT` 单独停。

### 追问清单

1. Linux `ptrace_attach` 的完整调用链是什么？
2. `SIGSTOP` 为什么不能被忽略/捕获？内核怎么实现？
3. signal-delivery-stop 和 group-stop 的区别？
4. ATTACH 后 tracer 的 `wait` 返回什么？`si_code` 是什么？
5. tracee 正在处理别的信号时，ATTACH 会怎样？
6. `PTRACE_SEIZE` 与 `ATTACH` 的差异？`INTERRUPT` 怎么工作？
7. 星绽的 `ptrace_stop` 是被哪条路径调用的？
8. 如果改成“停止标志”，要改哪些结构？
9. SMP 下 ATTACH 只停一个线程，为什么不是整个进程？
10. ATTACH 的 SIGSTOP 和用户自己 `kill(SIGSTOP)` 有什么区别？

### 创新切入点

> 显式 stop 请求（SEIZE + INTERRUPT）：attach 与 stop 解耦，避免信号副作用；
> 代价是新增状态、wait 编码、与 group-stop 的交互。

---

## 2. 为什么 tracee 存 tracer 用 `Weak`，而 tracer 存 tracee 用 `Arc`？

### 当前设计

```rust
// tracer
tracees: Once<Mutex<BTreeMap<Tid, Arc<Thread>>>>   // 强引用
// tracee
tracer: Weak<Thread>                                // 弱引用
```

`attach_to` 时插表 + `Arc::downgrade(tracer)`。

### 为什么

1. 防引用环：两边都 `Arc` 会 `tracer → tracee → tracer` 循环，永远不释放；
2. 所有权方向：tracer 拥有“trace 关系”，tracee 只是被 trace；
3. tracer 退出可感知：`Weak::upgrade` 失败 → `PTRACE_O_EXITKILL` 决策；
4. tracee 不应让 tracer 因被引用而无法退出。

### 代码锚点

- `ptrace/mod.rs:267` `attach_to`
- `ptrace/mod.rs:305` `get_tracee`
- `ptrace/mod.rs:343` `TraceeStatus`
- `ptrace/mod.rs:761` `TraceeState.tracer: Weak<Thread>`
- `ptrace/mod.rs:312` `clear_tracees`

### 代价/风险

- `Weak` 升级失败要处理 `Option`；
- `tracees` 表若忘记清理，tracee 晚释放；
- `wait` 的 `cleanup_exited_tracee` 与 `clear_tracees` 必须成对。

### 追问清单

1. `Arc`/`Weak` 的引用计数语义？
2. tracer 先退出，tracee 怎么感知？
3. `tracees` 表什么时候清理？谁清理？
4. 为什么不用 `Arc` + 手动 break cycle？
5. `Weak::upgrade` 失败的所有路径？
6. `PTRACE_O_EXITKILL` 在哪里实现？
7. 一个 tracee 能同时被两个 tracer trace 吗？
8. `clear_tracees` 的锁顺序是什么？
9. tracee 在表里但 tracer 已退出，会怎样？
10. 如果设计 `DebugGrant`，所有权怎么放？

### 创新切入点

> `DebugGrant`：tracer 持有、tracee 持可撤销 token；
> 所有权、撤销、审计都挂在这个对象上。

---

## 3. 权限只在 attach 时查一次，后续 PEEK/POKE 不再查，有什么风险？

### 当前设计

- attach/TRACEME：`check_alien_access_from`（uid/gid + capability + Yama）；
- 后续：只查“你是不是 tracer”+“tracee 是否 stopped”；
- 不重复查 uid/gid/Yama。

### 为什么

1. 性能：strace 每次 syscall 都停，逐次查 LSM 太贵；
2. 语义：attach 成功 = 内核认可这段关系；
3. Linux 同样：`ptrace_may_access` 在 attach 查，后续 `ptrace_check_attach` 只验证关系。

### 代码锚点

- `alien_access.rs:15` `check_alien_access_from`
- `security/lsm/modules/capability.rs:50`
- `security/lsm/modules/yama.rs:26`
- `syscall/ptrace.rs:148` `do_ptrace_attach` 调用门卫
- `ptrace/mod.rs:305` `get_tracee`（不再查凭证）

### 代价/风险

- tracee 之后 `setuid`/`exec` setuid，tracer 可能保留不该有的访问；
- 管理员改 Yama scope，已建立关系不会自动断；
- tracer 被攻破，可一直操作到 detach/exit；
- Linux 用 `dumpable` 等机制在边界做额外处理，但不是逐次重查。

### 追问清单

1. `ptrace_may_access` 具体检查什么？
2. `dumpable` 是什么？setuid 后怎么变？
3. Yama scope 0/1/2/3 的具体规则？
4. 为什么后续不查 uid/gid？
5. tracee exec setuid 程序后，tracer 还能读吗？
6. `CAP_SYS_PTRACE` 在哪个 user namespace 检查？
7. 同 uid 不同 gid 呢？
8. 怎么设计可撤销 capability？
9. 逐次重查的性能代价多大？
10. 星绽的 `check_alien_access_from` 和 Linux 的差异？

### 创新切入点

> 可撤销调试能力（capability）：带 scope、过期、凭证变化时撤销；
> 这是“最小权限”在 ptrace 上的落地。

---

## 4. `is_stopped: AtomicBool` 和 `Mutex<TraceeState>` 两个真相源，可能怎么不一致？

### 当前设计

```rust
struct TraceeStatus {
    is_stopped: AtomicBool,
    state: Mutex<TraceeState>,
}
```

`TraceeState` 含 `signal: StopDeliverySignal`、`user_context: Option<_>`、
`event`、`options`、`is_tracing_syscall`、`fs/gs/orig_rax`。

约定：停时写 state 再置 true；走时清 state 再置 false。

### 为什么两个

- `is_stopped` 快速判断，不想拿大锁；
- `Mutex<TraceeState>` 完整快照。

### 代码锚点

- `ptrace/mod.rs:343` `TraceeStatus`
- `ptrace/mod.rs:471` `do_ptrace_stop`
- `ptrace/mod.rs:591` `resume`
- `ptrace/mod.rs:370` `detach_tracer_with`
- `ptrace/mod.rs:579` `wait`
- `ptrace/mod.rs:571` `check_ptrace_stopped`
- `util.rs:50` `StopDeliverySignal`（Pending/Consumed/Injected/Empty）

### 可能不一致的窗口

1. `Injected`：resume 带信号时 `signal=Injected` 但 `is_stopped=false`（有意）；
2. detach：`is_stopped=false` 但 `user_context` 还没被阻塞中的 `do_ptrace_stop` 取走；
3. SIGKILL 打断：要同时清 signal/event/user_context + 置 false，漏一个就不一致；
4. 锁外读：`debug_assert!(!is_ptrace_stopped())` 在拿锁前读 Relaxed 原子。

### 追问清单

1. `is_stopped` 的读写分别在哪？
2. `StopDeliverySignal` 四态含义？
3. `WNOWAIT` 怎么影响状态？
4. resume 带信号为什么是 `Injected`？
5. SIGKILL 打断 stop 的路径？
6. detach 时 `user_context` 何时清？
7. 哪些路径可能不一致？
8. 怎么用 `enum TraceePhase` 重构？
9. `debug_assert` 应加在哪四处？
10. 有没有并发测试能暴露竞态？

### 创新切入点

> 单一 `enum TraceePhase`：`Running / Stopped { .. } / Detached`；
> `is_stopped()` 从枚举派生，非法状态不可表达。

---

## 5. 能不能把 attach/detach 协议编码进 Rust 类型？

### 当前设计

- 运行时检查：非法请求 → `EPERM`/`ESRCH`/`EIO`；
- `TraceeStatus` 共享在 `Arc`/`Weak` 里，状态在运行时变化。

### 为什么内核侧难做完整 typestate

1. 共享所有权：tracee 是 `Arc<Thread>`，类型状态要求转移所有权；
2. 状态在别的线程变：tracee 自己也在跑；
3. 异常路径（信号/退出/SIGKILL）随时插入。

### 哪里可以做

- 用户态 `DebugSession<Attached>` 单一所有者，天然适合；
- 内核侧：`enum TraceePhase` + 集中 `transition()` + `debug_assert`；
- `StopDeliverySignal` 已经是小状态机，可作锚点。

### 代码锚点

- `syscall/ptrace.rs:185` `PtraceRequest`
- `ptrace/mod.rs:761` `TraceeState`
- `util.rs:50` `StopDeliverySignal`
- 计划中的 `tools/ptrace-rs`（用户态类型库）

### 追问清单

1. Rust typestate 的基本模式？
2. 为什么内核侧难做完整 typestate？
3. `DebugSession<Attached>` 怎么设计？
4. `detach(self)` 与 `Drop` 怎么配合？
5. `trybuild` 编译失败测试怎么写？
6. 内核 `enum TraceePhase` 怎么迁移？
7. 状态转移表怎么穷尽测试？
8. 与 `StopDeliverySignal` 的关系？
9. 类型状态会不会影响可读性？
10. 怎么证明“非法状态不可表达”？

### 创新切入点

> A-lite：用户态类型状态库 + 内核 `enum` 状态机 + 编译失败负例。

---

## 6. 能不能给每次 ptrace 操作记审计日志，又不拖慢正常路径？

### 当前设计

- 无审计；
- 只有 `debug!`（编译期可关，不是审计）；
- 权限只在 attach 查，后续无记录。

### 为什么现在没有

1. 性能：ptrace 已在 stop/cont 上很贵；
2. 并发：多 tracer 写 + procfs 读；
3. 安全：审计可能泄露信息；
4. 不在赛题硬指标里（创新 D，已砍）。

### 如果要做

- 固定大小环形缓冲，不分配、不阻塞、覆盖最旧；
- 每条：`timestamp, tracer_tid, tracee_tid, request, addr, data, ret/errno`；
- 写：原子 `fetch_add` 拿槽位 + 固定字段 + 序列号防撕裂；
- 读：`/proc/<pid>/ptrace_audit` 只读快照；
- 开关：编译期 feature / 运行时 static key，关闭零成本；
- 权限：tracer 本人/root 可读。

### 代码锚点

- `syscall/ptrace.rs:30` `debug!`（不是审计）
- `fs/fs_impls/procfs/sys/kernel/yama.rs`（procfs 文件示例）
- 无现成环形缓冲，需要新写

### 追问清单

1. Linux 有 ptrace 审计吗？
2. 环形缓冲怎么做到无锁/低开销？
3. 多生产者怎么写？
4. procfs 怎么暴露快照？
5. 怎么限制读取权限？
6. 开/关开销怎么测？
7. 记录哪些字段？
8. 会不会泄露敏感数据？
9. 用 `SpinLock` 还是原子？
10. 最小可行版是什么？

### 创新切入点

> 只读快照 + 固定环形缓冲 + 开销测量；做不完写“未来工作”。

---

## 附：一张表

| # | 问题 | 当前规则 | 为什么 | 创新切入点 |
|---|---|---|---|---|
| 1 | SIGSTOP | attach 发 SIGSTOP，异步等停 | 复用信号/等待机制 | SEIZE + INTERRUPT |
| 2 | Weak/Arc | tracer 强引用 tracee，tracee 弱引用 tracer | 防环、所有权清晰 | `DebugGrant` |
| 3 | 权限一次 | attach 查一次，后续查关系 | 性能 + 语义 | 可撤销 capability |
| 4 | 两个真相源 | 原子 + Mutex | 快速判断 + 完整快照 | 单一 `enum TraceePhase` |
| 5 | typestate | 运行时 errno | 共享所有权、跨线程 | 用户态 typestate + 内核 enum |
| 6 | 审计 | 无 | 性能/并发/安全 | 环形缓冲 + procfs |

---

## 怎么用这份文档

1. 新开一个会话，先贴 §0 的上下文提示词；
2. 把“第 N 个问题”的标题填进去；
3. 一次只问一个，先让 AI 问你 3 个问题，确认你理解到哪；
4. 每个问题按“当前规则 → 代码锚点 → 追问清单”逐条过；
5. 想创新时，先写“主张 → 机制 → 证据”，没有证据就写“未来工作”。
