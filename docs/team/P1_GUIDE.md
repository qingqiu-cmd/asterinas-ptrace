# P1 教材：从“看懂”到“写出 ATTACH”

> 读者：P1（内核主干）。Rust 能读，OS 刚入门。
> 建议节奏：**2 天通读 + 1 周动手**。不要一口气读完，按 §0 的三遍法。
>
> 配套：[项目总览](README.md) ｜ [接口契约](interfaces.md) ｜ [沙盒](sandbox/ptrace-state-machine.html) ｜ [AI 提示词](AI_PROMPTS.md) ｜ [设计文档](../ptrace-design.md)

---

## 0. 这份指南怎么用（三遍法）

| 遍 | 做什么 | 时间 | 产出 |
|---|---|---|---|
| 第 1 遍 | 通读 §1–§5，只看图和表，不抠代码 | 40 分钟 | 能用自己的话讲“ptrace 在干嘛” |
| 第 2 遍 | 按 §7 读 4 个文件，带着问题读 | 2 小时 | 能指出 ATTACH 该改哪几行 |
| 第 3 遍 | 做 §11 沙盒 → 写 P1-1 → 跑测试 | 1–2 天 | 第一个 PR |

**每节末尾有“自测问题”**，答不上来就回去读，不要跳。

---

## 1. 一张图看懂星绽

```
┌──────────────────────────────────────────────┐
│ 用户态：GDB / strace / 我们写的 C 测试        │
│         ptrace(PTRACE_ATTACH, pid, ...)       │
└───────────────────┬──────────────────────────┘
                    │ syscall 指令（x86: syscall）
                    ▼
┌──────────────────────────────────────────────┐
│ 内核态：kernel/（纯 safe Rust）               │
│                                               │
│  syscall 分发  kernel/core/src/syscall/arch/x86.rs
│        │                                      │
│        ▼                                      │
│  sys_ptrace    kernel/core/src/syscall/ptrace.rs
│        │                                      │
│        ├─ 权限门：alien_access → capability → Yama
│        ├─ 状态机：TraceeStatus（ptrace/mod.rs）
│        └─ 寄存器：arch/x86/ptrace.rs
│                                               │
│  OSTD（ostd/，唯一允许 unsafe）                │
│   UserContext / VmIo / Waiter / 调度 / 页表   │
└──────────────────────────────────────────────┘
```

**framekernel 一句话**：内核是一整块地址空间（快），但被切成两层——
`ostd/` 是唯一能写 `unsafe` 的“框架层”，`kernel/` 是纯 safe Rust 的“服务层”。
所以你在 `kernel/` 里**不能写 `unsafe`**，所有危险操作都得走 OSTD 的安全 API。

**ptrace 为什么特殊**：普通 syscall 只操作“当前线程”；ptrace 要操作**另一个线程**——
暂停它、读它的寄存器、改它的内存。这是内核里少见的“跨线程 + 用户指定地址”操作，
所以它的权限、状态、内存访问都比普通 syscall 复杂。

**自测**：
1. `kernel/` 和 `ostd/` 谁可以写 `unsafe`？
2. 为什么 ptrace 比 `getpid` 复杂？

---

## 2. 一次系统调用发生了什么

以 `ptrace(PTRACE_ATTACH, pid, 0, 0)` 为例：

1. 用户态执行 `syscall` 指令，CPU 切到内核态；
2. `handle_syscall`（`kernel/core/src/syscall/mod.rs:384`）拿到系统调用号；
3. `syscall_dispatch` 查表：x86-64 的 `SYS_PTRACE = 101`（`syscall/arch/x86.rs:280`）；
4. 调到 `sys_ptrace(request, tid, addr, data, ctx)`（`syscall/ptrace.rs:21`）；
5. `sys_ptrace` 把 `request` 转成枚举，`match` 到具体分支；
6. 返回 `SyscallReturn::Return(0)`，或者 `Err(errno)`。

`Context` 里有什么（`thread/task.rs:58`）：

| 字段 | 含义 |
|---|---|
| `ctx.process` | 当前进程 |
| `ctx.posix_thread` | 当前 POSIX 线程（有 tid、凭证、tracee 状态） |
| `ctx.thread` | 当前线程（`&Thread`） |
| `ctx.thread_local` | 线程本地数据（用户上下文、FPU、orig_rax） |
| `ctx.task` | OSTD 的任务对象 |

**关键区别**：

- `Thread` 是“任务”本身；`PosixThread` 是“POSIX 语义”（tid、信号、凭证、被谁 trace）。
- 通过 `thread.as_posix_thread().unwrap()` 从 `Thread` 拿到 `PosixThread`。

**自测**：
1. `SYS_PTRACE` 在 x86-64 上是几号？在哪里分发？
2. `ctx.posix_thread` 和 `ctx.thread` 有什么区别？

---

## 3. ptrace 是什么（老师 / 学生）

| 比喻 | 内核里的东西 |
|---|---|
| 老师 | tracer（调试器线程） |
| 学生 | tracee（被调试线程） |
| 草稿纸 | tracee 的内存 |
| 铅笔盒 | 寄存器（`rax` 返回值、`rip` 下一条指令） |
| 红灯 / 暂停键 | ptrace-stop |
| 老师等通知 | `waitpid` |
| 老师说“继续” | `PTRACE_CONT` |
| 门卫 | capability + Yama |

### 3.1 四种 stop（先记前两种）

| 类型 | 什么时候 | 我们的状态 |
|---|---|---|
| signal-delivery-stop | 有信号要送给 tracee | ✅ 已实现 |
| syscall-stop | `PTRACE_SYSCALL` 下，进/出 syscall | ✅ 已实现 |
| ptrace-event-stop | fork/exec/exit 等事件 | 部分（exec/exit） |
| group-stop | 整个线程组停 | ❌ 不做 |

### 3.2 一次完整的 attach 生命周期

```
老师：ATTACH(学生)
   │  内核：检查权限、建立 tracer/tracee 关系、给学生发 SIGSTOP
   ▼
学生：停在 signal-delivery-stop（SIGSTOP）
   │  老师：waitpid 收到 WIFSTOPPED + SIGSTOP
   ▼
老师：GETREGS / PEEKDATA / POKEDATA ...
   ▼
老师：CONT 或 DETACH 或 KILL
```

**注意**：`ATTACH` 只是“发信号 + 建关系”，**不会等学生停下来**；
老师必须自己 `waitpid`。

### 3.3 权限：谁能调试谁

```
check_alien_access_from
   ├─ 同进程？直接放行（但 attach 层会拒绝“自己抓自己”）
   └─ 不同进程 → capability LSM（uid/gid 或 CAP_SYS_PTRACE）
                → Yama（scope 0/1/2/3）
```

默认 Yama `Relational`：**父进程可以 attach 子进程**；兄弟进程不行（除非有 CAP）。

**自测**：
1. `ATTACH` 之后，老师要做什么才能看到学生停下？
2. 父进程 attach 子进程，默认 scope 下能过吗？为什么？

---

## 4. 当前实现盘点

| request | 状态 | 谁 |
|---|---|---|
| TRACEME、PEEK/POKE、CONT、KILL、SINGLESTEP、GETREGS/SETREGS、SYSCALL、SETOPTIONS、GETEVENTMSG、GETSIGINFO | ✅ 已实现 | — |
| EXEC / EXIT 事件停、EXITKILL、TracerPid、wait 编码 | ✅ 已实现 | — |
| **ATTACH / DETACH** | ❌ **P1-1 / P1-2** | P1 |
| **GETREGSET / SETREGSET** | ❌ P2-1 | P2 |
| SEIZE / INTERRUPT / LISTEN | ❌（按 strace 需要） | P1 |
| clone 家族事件 | ❌ 明确不做 | — |
| FPU / XSTATE | ❌（按 GDB 需要） | P2 |
| 硬件观察点（DR） | ❌ 写“未来工作” | — |

**现有测试**：x86_64 上 24 个 ptrace 用例，全在
`test/initramfs/src/regression/process/ptrace/`，由 `run_test.sh:48` 接入。

**自测**：
1. 说出 3 个已实现的 request 和 3 个缺失的。
2. 为什么 clone 事件我们不做？

---

## 5. 我们的范围（12/20 前）

| 做 | 不做 / 降级 |
|---|---|
| ATTACH / DETACH | LISTEN、SYSEMU、GETFPXREGS |
| GETREGSET/SETREGSET `NT_PRSTATUS` | 完整 XSTATE（只在 GDB 必须时做） |
| GDB attach + 断点 + 单步 + detach | 硬件观察点（文档写“未来工作”） |
| strace `-p` 基础（`openat`） | clone 事件、`strace -f` |
| 回归 + 负向测试 | 大规模差分（5 个场景） |
| kselftest 尽力 | 审计 procfs |
| 设计文档 + 视频 | 独立 benchmark 大报告 |

**先绿，再秀**：实现 50% + 文档 20% + Demo 20% = 90%，创新只有 10%。

---

## 6. P1 的任务清单

| 编号 | 任务 | 验收 | 截止 |
|---|---|---|---|
| **P1-1** | ATTACH 最小闭环 | 父 attach 子，wait 到 `SIGSTOP`；GETREGS 可读 | 12/02 |
| **P1-2** | DETACH | detach 后子进程正常退出；注入信号能送达 | 12/04 |
| **P1-3** | 状态机不变量 | stop/resume/detach/wait 加 `debug_assert` | 12/05 |
| **P1-4** | 负向测试 | 非祖先 / 重复 attach / attach 自己 / scope=3 → 正确 errno | 12/06 |
| **P1-5** | SEIZE / INTERRUPT（按 strace 需要） | strace `-p` 能跑 | 12/09 |
| **P1-6** | `TraceeState.fpu` 保存/恢复（P2 前置） | FP 能读 | 12/08 |
| **P1-7** | kselftest + 性能 | 12/17 | 12/17 |

**P1-1 先只做**：找线程 → 过权限 → 建关系 → 发 SIGSTOP → wait 看到 SIGSTOP。
**不要**同时做 DETACH、SEIZE、clone。

---

## 7. 读代码路线（4 个文件，按顺序）

### 7.1 `kernel/core/src/syscall/ptrace.rs`（入口）

先看 `sys_ptrace` 的 `match`（35–143 行）和 `do_ptrace_attach`（148 行）。

带着 3 个问题读：

1. `PTRACE_TRACEME` 为什么不需要 `get_tracee`？
2. `do_ptrace_attach` 做了哪 4 件事？
3. 为什么 `PTRACE_CONT` 要先 `get_tracee`，再 `ptrace_continue`？

### 7.2 `kernel/core/src/process/posix_thread/ptrace/mod.rs`（状态机）

重点看：

- `attach_to`（267）：`tracees` 表 + `set_tracer`；
- `get_tracee`（305）：为什么只查当前线程的表；
- `do_ptrace_stop`（471）：tracee 怎么阻塞、tracer 怎么被唤醒；
- `resume`（591）：怎么从 stop 回到 running；
- `TraceeState`（761）：里面有哪些字段。

带 3 个问题：

1. 为什么 tracee 存的是 `Weak<Thread>`，tracer 存的是 `Arc<Thread>`？
2. `is_stopped` 和 `state.signal` 为什么要同时存在？
3. `do_ptrace_stop` 里 `drop(state)` 之后才 `pause`，为什么？

### 7.3 `util.rs`（编码）

- `PtraceContRequest`（18）：CONT / SINGLESTEP / SYSCALL 三种继续方式；
- `StopDeliverySignal`（50）：Pending / Consumed / Injected / Empty；
- `PtraceOptions`（128）：bitflags；
- `PtraceWaitStatus`（208）：怎么变成 `wait4` 的状态。

带 3 个问题：

1. `WNOWAIT` 时状态为什么不能从 Pending 变 Consumed？
2. `PTRACE_O_TRACESYSGOOD` 改的是哪一位？
3. 事件停的 wait status 怎么编码？

### 7.4 `arch/x86/ptrace.rs`（ABI）

- `CUserRegsStruct`（27）：27 个 `usize`，216 字节；
- `REG_RULES`（246）：每个寄存器的读写 + 校验策略；
- `check_user_offset`（372）：哪些 offset 合法。

带 3 个问题：

1. 为什么 `rip` / `rsp` 要检查“用户地址”？
2. `cs` / `ss` 为什么是固定值？
3. `POKEUSER` 写 DR 为什么返回 `EOPNOTSUPP`？

---

## 8. 最小知识清单（只学用得到的）

### Rust

| 概念 | 在本项目里的样子 | 你要会什么 |
|---|---|---|
| `Arc` / `Weak` | `tracees: BTreeMap<Tid, Arc<Thread>>`；tracee 存 `Weak<Thread>` | 为什么用 Weak 防循环引用 |
| `Mutex` | `TraceeStatus.state` | 加锁范围、锁顺序 |
| `Result` / `errno` | `return_errno_with_message!(Errno::EPERM, ...)` | 什么时候返回什么 errno |
| `bitflags` | `PtraceOptions` | `contains` / `from_bits` |
| `enum` + `match` | `PtraceRequest` | 穷尽匹配 |
| `#[cfg(target_arch)]` | x86 专属代码 | 为什么寄存器代码只在 x86 |
| `Waiter` | `do_ptrace_stop` 阻塞 | 阻塞/唤醒的基本模型 |

### OS

| 概念 | 一句话 | 在本项目里 |
|---|---|---|
| 进程 vs 线程 | 线程是调度单位，进程是资源单位 | `Process` / `Thread` / `tid` |
| 信号 | 异步通知；SIGSTOP 让进程停 | `enqueue_signal` / `ptrace_stop` |
| 阻塞/唤醒 | 线程 sleep，等别人叫醒 | `Waiter::pause_until_by` |
| 用户/内核态 | syscall 是入口 | `UserContext` |
| 虚拟内存 | 用户地址不能直接解引用 | `VmIo` / `read_alien` |
| TCB | 信任计算基 | `ostd/` 是唯一 unsafe |

> 不需要先学调度器、页表、文件系统。用到再查。

---

## 9. 加一个 request 的标准 6 步

以 ATTACH 为例：

1. **枚举**：在 `PtraceRequest` 加 `PTRACE_ATTACH = 16`（带注释）；
2. **分发**：在 `sys_ptrace` 的 `match` 加分支；
3. **状态方法**：在 `ptrace/mod.rs` 加需要的操作（如“按 tid 找线程 + 建关系”）；
4. **架构相关**：如果碰寄存器，才动 `arch/x86/ptrace.rs`（ATTACH 不用）；
5. **测试**：加 C 用例，接进 `run_test.sh`；
6. **文档**：更新 `docs/ptrace-design.md` + 自己的 journal。

**顺序不要反**：先枚举/分发，再状态，再测试。每步都能编译。

---

## 10. 测试与调试

### 跑基线

先把 Cargo 的 git 依赖切到 git CLI（容器里只需一次；否则会报
`SSL error: syscall failure`）：

```bash
mkdir -p ~/.cargo
printf '[net]\ngit-fetch-with-cli = true\n' > ~/.cargo/config.toml
```

然后用**常驻容器**（别每次 `--rm`，否则 Cargo/Nix 缓存全丢）：

```bash
# 第一次：起一个带名字的容器
docker run -it --name asterinas-dev --privileged --network=host -v /dev:/dev \
  -v /home/oscamp/asterinas:/root/asterinas \
  asterinas/dev:0.19.0-20261012

# 容器里
cd /root/asterinas
make kernel
make run_kernel AUTO_TEST=regression

# 以后重进
docker start -ai asterinas-dev
```

> 如果 `docker ps` 里已经有一个运行的 dev 容器，直接
> `docker exec -it <名字> bash`，不用新建。

> **已知环境问题（11/28）**：完整 `AUTO_TEST=regression` 会在 `fs` 的
> **exfat 挂载**处失败（`mount_block_device(..., "exfat")` → `EINVAL`），
> 与本项目无关，10/25 的旧日志也有同样的错误。它会让 `set -e` 的回归脚本
> 在 `process` 之前中止，所以看不到 ptrace 结果。
>
> **基线改成“只跑 ptrace 用例”**：
>
> ```bash
> # 容器里：带回归测试启动，但不自动跑
> make run_kernel ENABLE_REGRESSION_TEST=true
> # 等出现 ~ # 提示符，在 guest 里执行：
> cd /test/process/ptrace
> ./ptrace
> ./set_options
> ./debugger
> ./read_write_regs
> # 每个都应打印 "... summary: N tests passed, 0 tests failed"
> # 最后 exit 退出 QEMU
> ```

看 `qemu.log`：

```bash
grep -n "All regression tests passed" qemu.log
grep -n "ptrace" qemu.log | tail
```

### 加一个 C 测试

放在 `test/initramfs/src/regression/process/ptrace/`，
用 `FN_TEST` / `TEST_SUCC` / `TEST_ERRNO` / `TEST_RES`，
再在 `process/run_test.sh:48` 加一行。

### 调试

- `debug!("...")` 日志会进 `qemu.log`；
- 内核 panic 会打印栈；
- `make check` 查格式/clippy；
- 复杂问题用 `make gdb_server` + `make gdb_client` 调**内核**（不是用户态 tracee）。

### 常见错误

| 现象 | 原因 |
|---|---|
| `ESRCH` | 没找到 tracee / 没停在 ptrace-stop |
| `EPERM` | 已经有人 trace / 权限不够 |
| `EIO` | 非法 request / 非法寄存器值 / 内存读写失败 |
| panic | 你假设了某个 `Option` 一定是 `Some` |

---

## 11. 沙盒：先在小游戏里实现一次

打开：

```
docs/team/sandbox/ptrace-state-machine.html
```

用浏览器打开（WSL 里 `explorer.exe docs/team/sandbox/`，或 `python3 -m http.server`）。

页面里有一个 `transition(state, action)` 的 TODO，你要实现：

- `ATTACH` / `WAIT` / `CONT` / `DETACH` / `KILL` / `EXIT`
- 非法操作返回 `EPERM` / `ESRCH`
- 点“运行测试”，全绿为止

**它和内核的对应关系**：

| 沙盒 | 内核 |
|---|---|
| `phase: attached` | tracer 已建立，tracee 在跑 |
| `phase: stopped` | `is_stopped == true`，`state.signal` 有值 |
| `error: EPERM` | `set_tracer` 返回 EPERM |
| `error: ESRCH` | `check_ptrace_stopped` 返回 ESRCH |

做完这个，你就把 P1-1/P1-2 的状态迁移在脑子里跑过一遍了。

---

## 12. “工作流”是什么 & 怎么最高效用 AI

### 12.1 工作流 = 固定下来的“做事顺序 + 交接物”

它解决的是：**同一类事，不要每次重新想**。

| 工作流 | 顺序 | 交接物 |
|---|---|---|
| Git 工作流 | 同步 → 分支 → 改 → 提交 → 推 → PR → review → 合并 → 同步 | commit / PR |
| 调试工作流 | 复现 → 看日志 → 缩小范围 → 最小修复 → 回归 | 复现命令 + 日志 |
| AI 工作流 | 给上下文 → 要计划 → 自己写 → 跑测试 → 要 review | 提示词 + diff |
| 每日工作流 | 站会 → 一个任务 → 提交 → 日志 → 镜像 | journal |

### 12.2 最高效用我的方式

**低效**：

- “帮我写完 ATTACH”（我给了你也学不会，而且容易错）；
- 不给上下文，只贴一句“报错了”；
- 一次问十个问题；
- 代码没跑就贴给我看。

**高效**：

1. **一次一个任务**：把 `docs/team/AI_PROMPTS.md` §1 整段发我，再补一句“现在做 P1-1”；
2. **先要计划**：让我给 5 行步骤和要改的文件，不要直接要代码；
3. **你写，我 review**：你写完贴 `git diff`，我按“必须改/建议改”分类；
4. **报错给全**：命令 + 完整报错 + `git status` + 你试过什么；
5. **让我解释**：看不懂某段代码，用 §6 的“类比 + 调用链 + 不变量”提示词；
6. **每天收工**：更新 journal，跑 `mirror.sh`，把当天结论写进 `PROJECT_JOURNAL.md`。

### 12.3 一句话

> 我不是“代写”，是“教练 + 审稿人 + 第二双眼睛”。
> 你负责想清楚和动手，我负责指出你没想到的边界。

---

## 13. 第一周日程（11/28 – 12/04）

| 日期 | P1 做什么 | 产出 |
|---|---|---|
| 11/28（今天） | 跑基线；通读 §1–§5；打开沙盒 | 基线绿 + 沙盒测试绿 |
| 11/29 | 读 §7 四个文件；写 ATTACH 思路（不写代码） | 一页思路 |
| 11/30 | 写 ATTACH 骨架：找线程 + 权限 + 建关系 | 能编译 |
| 12/01 | 发 SIGSTOP；写 `attach_basic.c` | 第一次 stop |
| 12/02 | 调通 wait/GETREGS；PR | **M1** |
| 12/03 | DETACH 骨架 | 能 detach |
| 12/04 | DETACH 信号 + 负向测试；PR | **M2** |

---

## 14. 自测（能答上来再动手）

1. `kernel/` 为什么不能写 `unsafe`？
2. `sys_ptrace` 在哪个文件、哪一行分发？
3. `ATTACH` 之后，tracee 为什么会停？
4. `wait` 的 `WNOWAIT` 改的是哪个状态？
5. `TraceeState` 里 `user_context` 什么时候是 `Some`？
6. 为什么 tracee 存 tracer 用 `Weak`？
7. `get_tracee` 找不到时返回什么 errno？
8. `PTRACE_POKEUSER` 写 DR 为什么不行？
9. 父进程 attach 子进程，Yama 默认会放行吗？
10. 加一个 request 的 6 步是什么？

> 答不上来的，回到对应小节；不要带着模糊概念写内核代码。
