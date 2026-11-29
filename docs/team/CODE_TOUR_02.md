# 代码导览 02：`ptrace/mod.rs`

> 文件：`kernel/core/src/process/posix_thread/ptrace/mod.rs`（827 行）
> 读者：P1。配合 [P1_GUIDE.md](P1_GUIDE.md) §7.2。
> 目标：读完后能画出 `TraceeStatus` 的状态图，并指出 ATTACH 要改哪几行。

---

## 0. 这个文件在整条链里的位置

```
syscall/ptrace.rs        请求解析、分发、参数检查
        │
        ▼
ptrace/mod.rs            ★ 状态层：谁 trace 谁、停没停、怎么停/走
        │
        ├─ ptrace/util.rs        编码：options / event / wait status
        └─ arch/x86/ptrace.rs    寄存器字节布局（P2 的地盘）
```

**一句话**：`syscall/ptrace.rs` 决定“做什么”，`ptrace/mod.rs` 决定“现在能不能做、做完状态怎么变”。

---

## 1. 文件地图

| 行 | 内容 |
|---|---|
| 34–254 | `impl PosixThread` 的公开方法（给 syscall 层调） |
| 256–341 | `attach_to` / `tracees` / `get_tracee` / `clear_tracees` |
| 343–470 | `TraceeStatus` 结构 + stop 的三个入口 |
| 470–620 | `do_ptrace_stop`（核心）+ `resume` |
| 620–760 | 寄存器、内存、options、event、siginfo |
| 761–827 | `TraceeState` 字段与 `NOT_A_SYSCALL` |

---

## 2. 两个结构体：为什么是 `AtomicBool` + `Mutex`

```rust
// 343
pub(super) struct TraceeStatus {
    is_stopped: AtomicBool,
    state: Mutex<TraceeState>,
}
```

- `state` 保护**数据**：tracer、stop 信号、event、options、寄存器快照；
- `is_stopped` 是一个**无锁标志**，给“等待条件”用：

```rust
// 508
waiter.pause_until_by(
    || (!self.is_ptrace_stopped()).then_some(()),
    PauseReason::StopByPtrace,
)
```

这个闭包会在**睡眠/唤醒路径**里被反复调用。如果它去抢 `state` 的锁，
而唤醒方（`resume`/`detach`）正拿着锁，就会死锁。所以用 `AtomicBool` 做握手。

**代价**：两个真相源可能不一致。这是 P1-3 要加 `debug_assert` 的地方。

---

## 3. `attach_to` / `set_tracer`：P1-1 的核心

```rust
// 267
pub(crate) fn attach_to(
    &self,
    tracer_thread: &Arc<Thread>,
    tracee_thread: Arc<Thread>,
) -> Result<()> {
    let tracees = self.tracees.call_once(|| Mutex::new(BTreeMap::new()));
    // Lock order: tracer.tracees -> tracee.tracee_status
    let mut tracees = tracees.lock();
    if tracer_thread.is_exited() {
        return Ok(());
    }
    let tracee = tracee_thread.as_posix_thread().unwrap();
    tracee.set_tracer(Arc::downgrade(tracer_thread))?;
    tracees.insert(tracee.tid(), tracee_thread);
    Ok(())
}
```

逐行：

1. `tracees` 是 `Once<Mutex<BTreeMap<Tid, Arc<Thread>>>>`：tracer 第一次 attach 时才创建；
2. **锁顺序**：先拿 `tracer.tracees`，再拿 `tracee.tracee_status`（`set_tracer` 里）；
   反过来会死锁；
3. `tracer_thread.is_exited()`：tracer 已经退出，就当作“立刻 detach”，不建立关系
   （对齐 Linux `ptrace_attach` 的 `PTRACE_O_EXITKILL` 处理）；
4. `set_tracer(Arc::downgrade(tracer_thread))`：tracee 只存 **Weak**；
   如果存 `Arc`，tracer 的 `tracees` 存 tracee 的 `Arc`，就形成引用环，永远不释放；
5. `tracees.insert(tid, tracee_thread)`：tracer 存 **Arc**，保证 tracee 不会在 map 里悬空。

`set_tracer`（`TraceeStatus` 的，360 行）：

```rust
fn set_tracer(&self, tracer: Weak<Thread>) -> Result<()> {
    let mut state = self.state.lock();
    if state.tracer().is_some() {
        return_errno_with_message!(Errno::EPERM, "the thread is already being traced");
    }
    state.tracer = tracer;
    Ok(())
}
```

- 已经有人 trace → `EPERM`；
- 失败时**没有**动 `tracees` 表（因为 `?` 在 `insert` 之前），不会留下半截状态。

**P1-1 要做的**：在 `attach_to` 成功之后，给 tracee 发 `SIGSTOP`。
顺序必须是“先插表、再发信号”（见 §9）。

---

## 4. `ptrace_stop` → `do_ptrace_stop`：一次 stop 的完整握手

### 4.1 入口

```rust
// 389
fn ptrace_stop(&self, signal: DequeuedSignal, ctx: &Context, user_ctx: &mut UserContext)
    -> PtraceStopResult
{
    let state = self.state.lock();
    let Some(tracer) = state.tracer() else {
        return PtraceStopResult::NotTraced(Some(signal));
    };
    let wait_status = PtraceWaitStatus::from_signal(signal.signal().num());
    self.do_ptrace_stop(state, tracer, signal, wait_status, None, ctx, user_ctx)
}
```

- 没有 tracer → 原样把信号还回去（`NotTraced`），继续正常信号投递；
- 有 tracer → 计算 wait status（例如 `SIGSTOP`），进入 `do_ptrace_stop`。

### 4.2 核心

```rust
// 471（节选）
debug_assert!(!self.is_ptrace_stopped());

state.signal.stop(signal, wait_status);   // Pending(signal, status)
state.event = event;
#[cfg(target_arch = "x86_64")]
{
    let supp = ctx.thread_local.supp_user_context();
    state.fs_base = Some(supp.fs_base().get());
    state.gs_base = Some(supp.gs_base().get());
    state.user_context = Some(user_ctx.clone());
    state.set_orig_syscall_ret(ctx.thread_local.orig_syscall_ret());
}
self.is_stopped.store(true, Ordering::Relaxed);
drop(state);                              // ★ 必须先放锁

// 通知 tracer：SIGCHLD | CLD_TRAPPED
tracer.enqueue_signal(Box::new(RawSignal::new({ ... })));
tracer.process().children_wait_queue().wake_all();

// 阻塞自己，直到 is_stopped 变回 false
let waiter = Waiter::new_pair().0;
if waiter.pause_until_by(
    || (!self.is_ptrace_stopped()).then_some(()),
    PauseReason::StopByPtrace,
).is_err() {
    // 被 SIGKILL 打断：清状态，返回 Interrupted
    ...
    return PtraceStopResult::Interrupted;
}

// 被 CONT/DETACH 唤醒：取走信号和寄存器快照
let mut state = self.state.lock();
let signal = state.signal.clear();
state.event = None;
*user_ctx = state.user_context.take().unwrap();
...
PtraceStopResult::Continued(signal)
```

### 4.3 为什么要这样写

| 动作 | 原因 |
|---|---|
| **先保存 `user_context` / fs / gs / orig_rax** | tracee 在 stop 期间可以被 tracer 改寄存器；这些快照是 `GETREGS` 的数据源 |
| **`is_stopped = true` 在通知 tracer 之前** | tracer 的 `wait` 先看到 “stopped”，再看到通知；顺序反了会漏掉 stop |
| **`drop(state)` 再阻塞** | 否则 tracer 的 `resume` / `detach` 拿不到 `state` 锁，永远唤不醒 → 死锁 |
| **用 `Waiter` + `pause_until_by`** | 把当前任务挂起；`pause_until_by` 会把 waker 登记到 `PosixThread.signalled_waker` |
| **`PauseReason::StopByPtrace`** | 这种睡眠**只能被 SIGKILL 打断**（`has_pending_sigkill`），其它信号不会破坏 ptrace-stop |
| **唤醒后重新拿锁、取走 `signal`** | 这个信号就是 `CONT` 时注入的信号（或者原来的 stop 信号），要交给信号投递路径 |

### 4.4 谁负责唤醒

- `ptrace_continue`（140）→ `TraceeStatus::resume`（591）→ 清 `is_stopped`；
- 然后 `ptrace_continue` 调 `self.wake_signalled_waker()`（`posix_thread/mod.rs:250`）；
- `wake_signalled_waker` 找到 `signalled_waker` 里的 `Waker`，`wake_up()`。

`enqueue_signal` 也会调 `wake_signalled_waker`——所以 `SIGKILL` 能把 tracee 从 stop 里叫醒，
让 `pause_until_by` 的 `cancel_cond` 返回 `EINTR`。

---

## 5. `resume`：从 stop 回到 running

```rust
// 591
fn resume(&self, request: PtraceContRequest, ctx: &Context) -> Result<()> {
    let mut state = self.state.lock();
    self.check_ptrace_stopped(&state)?;

    if let Some(sig_num) = request.sig_num() {
        let signal = Box::new(UserSignal::new_kill(sig_num, ctx));
        state.signal.inject(signal);
    } else {
        state.signal.clear();
    }

    #[cfg(target_arch = "x86_64")]
    {
        let user_context = state.user_context.as_mut().unwrap();
        if matches!(request, PtraceContRequest::SingleStep(_)) {
            arch_ptrace::enable_single_step(user_context);
        } else {
            arch_ptrace::disable_single_step(user_context);
        }
    }

    state.is_tracing_syscall = matches!(request, PtraceContRequest::Syscall(_));
    self.is_stopped.store(false, Ordering::Relaxed);
    Ok(())
}
```

- `check_ptrace_stopped`：没停 → `ESRCH`；
- 有信号 → `inject`（`StopDeliverySignal::Injected`），无信号 → `clear`；
- `SingleStep` → 置 `RFLAGS.TF`；
- 只有 `SYSCALL` 才把 `is_tracing_syscall` 置 true；
- **`resume` 自己不唤醒**，由 `ptrace_continue` 调 `wake_signalled_waker`。

> 这里就是 P1-2 DETACH 要复用的逻辑：detach = “注入信号 + 清关系 + 唤醒”。

---

## 6. `detach_tracer_with` / `clear_tracees`

```rust
// 370
fn detach_tracer_with<F>(&self, detach_callback: F)
where F: FnOnce(&TraceeState)
{
    let mut state = self.state.lock();
    state.tracer = Weak::new();
    #[cfg(target_arch = "x86_64")]
    if let Some(user_context) = state.user_context.as_mut() {
        arch_ptrace::disable_single_step(user_context);
    }
    state.is_tracing_syscall = false;
    detach_callback(&state);
    self.is_stopped.store(false, Ordering::Relaxed);
}
```

- 清 tracer、关单步、清 syscall 跟踪；
- 回调给 `clear_tracees` 检查 `PTRACE_O_EXITKILL`；
- **注意**：回调参数是 `&TraceeState`（不可变），所以不能在回调里 `state.signal.inject(...)`。
  这是 P1-2 DETACH 要处理的一个小接口问题（可能需要改成 `&mut`，或单独写一个 detach-with-signal）。

`clear_tracees`（312）在 tracer 退出时：

1. 拿 `tracer.tracees` 锁；
2. 对每个 tracee `detach_tracer_with`；
3. 如果 options 里有 `PTRACE_O_EXITKILL`，收集起来；
4. 释放锁后，逐个 `enqueue_signal(SIGKILL)`。

> 锁顺序仍然是 `tracer.tracees → tracee.tracee_status`。

---

## 7. `wait` / `get_regs` / `peek_data`

### `wait`（579）

```rust
let mut state = self.state.lock();
if !self.is_ptrace_stopped() { return None; }
state.signal.wait(options)
```

- 先看 `is_stopped`，避免和 `detach`/`resume` 竞争；
- `WNOWAIT` 时 `StopDeliverySignal::wait` 保持 `Pending`，否则变 `Consumed`。

### `get_regs`（621）

```rust
let state = self.state.lock();
self.check_ptrace_stopped(&state)?;
let user_context = state.user_context.as_ref().unwrap();
let fs_base = state.fs_base.unwrap();
let gs_base = state.gs_base.unwrap();
let mut regs = CUserRegsStruct::from_regs(user_context, fs_base, gs_base);
regs.orig_rax = state.orig_syscall_ret;
```

- 读的是**stop 时保存的快照**，不是 tracee 现在的实时寄存器（它正睡着）；
- `orig_rax` 单独存，因为 `UserContext` 里没有这个字段。

### `peek_data`（697）

```rust
let state = self.state.lock();
self.check_ptrace_stopped(&state)?;
let process = process.upgrade().unwrap();
let vmar_guard = process.lock_vmar();
let vmar = vmar_guard.as_ref()...;
let mut value = [0u8; size_of::<usize>()];
let mut writer = VmWriter::from(value.as_mut_slice()).to_fallible();
match vmar.read_alien(addr, &mut writer) {
    Ok(bytes) if bytes == value.len() => Ok(usize::from_ne_bytes(value)),
    _ => Err(EIO),
}
```

- 必须先停住，否则 tracee 的内存可能正在变；
- 走 `VmIo`（`read_alien`），不裸解引用；
- 只读一个 `usize`，读不满 → `EIO`。

---

## 8. `TraceeState` 字段

```rust
// 761
struct TraceeState {
    tracer: Weak<Thread>,
    signal: StopDeliverySignal,
    event: Option<PtraceEvent>,
    options: PtraceOptions,
    is_tracing_syscall: bool,
    #[cfg(x86)] user_context: Option<UserContext>,
    #[cfg(x86)] fs_base: Option<FsBase>,
    #[cfg(x86)] gs_base: Option<GsBase>,
    #[cfg(x86)] orig_syscall_ret: usize,
}
```

| 字段 | 作用 | 什么时候有值 |
|---|---|---|
| `tracer` | 谁在 trace 我 | attach 后 |
| `signal` | 当前 stop 的信号 + wait 状态 | stop 时 `Pending`，wait 后 `Consumed` |
| `event` | fork/exec/exit 事件 | event-stop 时 |
| `options` | `PTRACE_O_*` | SETOPTIONS 后 |
| `is_tracing_syscall` | 是否在 syscall 停 | `PTRACE_SYSCALL` 后 |
| `user_context` | 寄存器快照 | stop 时 `Some`，resume 后 `None` |
| `fs_base` / `gs_base` | 段基址 | 同上 |
| `orig_syscall_ret` | 原始 syscall 号 | syscall-stop 时；否则 `NOT_A_SYSCALL` |

---

## 9. 三个“啊哈”点

1. **stop 不是“睡一觉”，是一次握手**：
   `is_stopped`（旗子）+ `Waiter`（睡觉）+ `SIGCHLD/CLD_TRAPPED`（通知）+ `wait`（取状态）。
2. **锁必须在阻塞前放掉**：
   否则 tracer 的 `resume`/`detach` 拿不到 `state`，tracee 永远醒不过来。
3. **`Weak` 是为了防环**：
   tracer 的 `tracees` 存 `Arc`，tracee 的 `tracer` 存 `Weak`；
   两边都 `Arc` 就泄漏。

---

## 10. P1 要注意的风险

| 风险 | 位置 | 影响 |
|---|---|---|
| 两个真相源 | `is_stopped` + `state` | 极端并发下可能不一致；P1-3 加断言/合并 |
| `debug_assert` 只在 debug 生效 | `do_ptrace_stop:484` | release 下重复 stop 可能覆盖状态 |
| detach 回调不可变 | `detach_tracer_with:370` | P1-2 注入信号需要改签名或新函数 |
| `attach_to` 不检查 tracee 是否退出 | `:267` | 目标刚死时可能建立无效关系 |
| `get_tracee` 只查当前线程的表 | `:305` | 非 tracer 线程调用会 `ESRCH`（Linux 更宽松） |

---

## 11. 自测

1. `attach_to` 的锁顺序是什么？反过来会怎样？
2. 为什么 tracee 存 `Weak<Thread>`，tracer 存 `Arc<Thread>`？
3. `do_ptrace_stop` 为什么在 `pause` 前 `drop(state)`？
4. `is_stopped` 为什么不能用 `state` 里的一个 bool 代替？
5. `PauseReason::StopByPtrace` 下，什么信号能打断 stop？
6. `resume` 自己唤醒 tracee 吗？谁负责唤醒？
7. `wait` 的 `WNOWAIT` 改的是哪个状态？
8. `get_regs` 读的是实时寄存器还是快照？
9. `peek_data` 为什么要先 `check_ptrace_stopped`？
10. P1-2 的 DETACH 复用 `resume` 的哪几行？还差什么？
