# 三人合作总览（分工与计划）

> **新队友先读 [加入手册](ONBOARDING.md)**（从零到第一个 PR，含全部命令）。
> 本篇讲分工、全局功能和六周节奏。
> 相关文件：[加入手册](ONBOARDING.md) ｜ [命令速查](CHEATSHEET.md) ｜ [AI 提示词](AI_PROMPTS.md) ｜ [P1 教材](P1_GUIDE.md) ｜ [状态机沙盒](sandbox/ptrace-state-machine.html) ｜ [接口契约](interfaces.md) ｜ [Git 工作流](git-workflow.md) ｜ [设计文档](../ptrace-design.md) ｜ [比赛提交](../competition/SUBMISSION.md)
>
> **12/15 晚更新**：最终截止为 **12/24**（内部目标 12/23）；12/18 功能冻结、12/19 内核冻结、12/20 全部代码冻结。可选项目与创新点见 [HANDOFF](HANDOFF.md) §10/§14 和 [README](../../README.md) 的“创新点与我们的不同”。

---

## 0. 概述

本项目旨在给星绽装一套 ptrace（调试器接口），让 GDB、strace 这样的工具能够接入使用，从而暂停、查看、修改另一个程序。
小组内任务按照“内核主干、寄存器翻译、工具与证据”三条线并行推进；最后阶段再一起完成 GDB、strace、kselftest 这些“必须三部分板块都完成才能跑通”的全局功能。

---

## 1. 车间里的比喻，先建立直觉

### 1.1 员工与车间主管

- **进程** = 车间里的一名员工，被安排在某个工位上做某项任务，处于某个工作状态。
- **内存** = 他工位上的物料、记录和草稿。
- **寄存器** = 他手边正在用的工具和当前工序单（`rax` 是刚算出的结果，`rip` 是下一步要做的工序）。
- **调试器** = 质检 / 车间主管。

后面说到进程，都指“某员工处于某个工作状态（被安排做什么任务）”，不是被检修的物件。

平时主管进不到员工的工位上，也看不到他的工序单和工位记录，这是厂里的隔离规定（好事）。`ptrace` 是调度系统给主管开的一条受监管通道：审批通过后，主管可以让员工挂牌停工，查看或调整他的工序单和工位记录，或者让他只做一个工序。

### 1.2 暂停与登记

员工不能想停就停，必须由车间调度系统（内核）挂上“停工牌”，并且停在一个明确的工序节点：

```
员工在干活 → 调度系统挂牌 → 员工停在某个工序节点（ptrace-stop）
                              │
                              ├─ 为什么停？信号？断点？系统调用？
                              └─ 主管用 wait() 收到“已停工”的回执
主管看完 → 说“复工” → 员工接着干活
```

调度系统要记三件事：**停没停、为什么停、停在哪个状态**。这就是状态机，也是 P1 的主要工作。

### 1.3 门禁与权限

“主管能不能进员工的工位”不是主管自己说了算，是两道门禁说了算：

```
主管申请 attach
   → 门禁 A（capability）：你俩是同一个用户吗（同车间工牌）？不是的话有厂部通行证（CAP_SYS_PTRACE）吗？
   → 门禁 B（Yama）：你是他的直属班长 / 工段长（父进程 / 祖先进程）吗？不是的话有特权吗？
   → 都放行，才允许 attach
```

在星绽里，门禁 A 在 `security/lsm/modules/capability.rs`，门禁 B 在 `security/lsm/modules/yama.rs`。**P1 只负责调用门禁，不负责改门禁。**

### 1.4 带标签的料箱（GETREGSET）

老接口 `PTRACE_GETREGS` 像把整个工具箱直接递出去，格式固定。新接口 `PTRACE_GETREGSET` 像给一个贴着标签的料箱：

- 标签 `NT_PRSTATUS` → 标准件箱：通用寄存器（216 字节）；
- 标签 `NT_X86_XSTATE` → 精密件箱：浮点/SIMD 寄存器（一大块）；
- 标签由主管指定，调度系统按标签装箱。

GDB 和 strace 现在都优先用这个带标签的料箱。**P2 的工作就是把箱子装对。**

---

## 2. 赛题能力翻译成人话

| 赛题能力 | 人话 | 对应 request | 现在有没有 | 谁负责 |
|---|---|---|---|---|
| 附着 / 分离 | 主管接管 / 放开员工 | `ATTACH` / `DETACH` | ❌ 没有 | **P1** |
| 内存读写 | 看 / 改草稿纸 | `PEEKDATA` / `POKEDATA` | ✅ 有 | P1 维护 |
| 通用寄存器 | 看 / 改工序单 | `GETREGS` / `SETREGS` / `GETREGSET` | 部分有 | **P2** |
| 单步 | 走一步停一下 | `SINGLESTEP` | ✅ 有 | P3 验证 |
| 断点 | 到某一行就停 | `POKEDATA(0xCC)` + `CONT` | ✅ 有 | P3 验证 |
| 观察点 | 某个变量被改就停 | `POKEUSER` 写 DR0–DR7 | ❌ 没有（难） | **P2** |
| 系统调用追踪 | 记录每次进内核 | `SYSCALL` + `GETREGSET` | 部分有 | P1 + P2 |
| 最小权限 | 门禁 / 审批岗 | Yama / capability | ✅ 有 | P1 写负向测试 |

> “部分有” = 有 `GETREGS`，但没有 `GETREGSET`。

---

## 3. 为什么这样切成三份

不是按“难易”切，是**按代码的层**切。层与层之间只有一个很窄的接缝，
所以三个人可以同时干活，最后再拼。

```
   GDB / strace / 我们自己的 tracer          ← 用户态（P3 的战场）
              │  ptrace(...) 系统调用
              ▼
        sys_ptrace 分发                       ← P1
              │
              ├── 门禁：capability → Yama      ← 已有，P1 只调用
              ├── 状态机：stop/resume/detach   ← P1
              └── 寄存器翻译：GETREGSET        ← P2
                        │
                        ▼
              x86 寄存器 / FPU / DR            ← P2
```

三条线的**接缝只有两个**：

1. **P1 ↔ P2**：`TraceeStatus::get_regset/set_regset(...)`
   （P1 负责“锁住状态、取出寄存器快照”，P2 负责“把快照变成字节”）。
2. **P2 ↔ P3**：Linux 规定的字节格式（`struct user_regs_struct`、XSAVE、iovec）。
   P3 的 C 测试**只认 Linux 的格式，不认内核实现**。

接缝的完整签名写在 [interfaces.md](interfaces.md)，**改签名要先开会**。

---

## 4. 三个人分别做什么

> 角色建议：**P1 给最懂 Rust / 内核的人**（大概率是你）；
> P2 给细心、愿意查手册的人；P3 给喜欢写脚本、做文档、做 Demo 的人。
> 如果队里有人比你更强，让他打 P1——P1 是关键路径。

### P1 · 内核主干（“门禁 + 挂牌 / 复工”）

**一句话**：让“attach 别人”在内核里成立，并保证任何时刻状态不乱。

**你要写的代码**（都在 `kernel/core/src/process/posix_thread/ptrace/` 和
`kernel/core/src/syscall/ptrace.rs`）：

1. `PTRACE_ATTACH`（值 16）：
   - 用 `pid_table::pid_table_mut().get_thread(tid)` 按 tid 找到目标线程
     （这个 API 已经存在，`kernel/core/src/process/pid_table.rs:117`，
     用法参考 `kernel/core/src/process/kill.rs:93`）；
   - 拒绝“自己抓自己 / 同进程”；
   - 调现成的 `check_alien_access_from(..., ATTACH_WITH_REAL_CREDS)` 过门禁；
   - 调现成的 `attach_to(...)` 建立 tracer 关系；
   - 给目标发一个 `SIGSTOP`，让它在“信号停”上停下来。
2. `PTRACE_DETACH`（值 17）：
   - 只有停在 ptrace-stop 时才能 detach；
   - 可选地把 `data` 里的信号注入，然后让 tracee 继续跑；
   - 把 tracee 从 tracer 的 `tracees` 表里删掉、清掉 tracer 关系、
     关掉单步和 syscall 跟踪、清掉 options；
   - **难点**：detach 时那个“注入的信号”不能被丢掉（见 interfaces.md 的接缝 A）。
3. 状态机的“不变量”：
   - 现在 `is_stopped: AtomicBool` 和 `state: Mutex<TraceeState>` 是两个真相源
     （`ptrace/mod.rs:343`）。你不需要大改，只要在 stop / resume / detach / wait
     四处加 `debug_assert!`，把“停住时一定有 user_context、一定没有 tracer 的空窗”
     这些规则钉死。
4. 负向测试：非祖先 attach → `EPERM`、重复 attach → `EPERM`、
   attach 自己 → `EPERM`、scope=3 → `EPERM`。

**你先要搞懂**：`man 2 ptrace` 的 ATTACH/DETACH 两节；
Linux `kernel/ptrace.c` 里的 `ptrace_attach()` / `ptrace_detach()`；
Yama 的 scope 含义。
**三个坑（提前说，省你两天）**：
1. **先插表、再发 SIGSTOP**。顺序反了，`wait` 可能找不到这个 tracee。
2. 目标可能已经停了、正在睡眠、或者快死了——先检查，再动手。
3. DETACH 时注入的信号不能丢。现在 `detach_tracer_with` 的回调只给
   `&TraceeState`（`ptrace/mod.rs:372`），你可能需要把它改成 `&mut`，
   先把信号塞进 `state.signal`，再唤醒 tracee。
**第一个实验**：在 Linux 上写 10 行 C，ATTACH 后调 `PTRACE_GETSIGINFO`，
把 `si_code / si_pid / si_uid` 记下来。星绽要一致，不要靠猜。
**绝对不要碰**：`kernel/core/src/arch/x86/ptrace.rs`（P2 的地盘）、
`test/` 下的测试框架（P3 的地盘）。
**验收**：父进程 attach 子进程，`waitpid` 收到 `WIFSTOPPED && WSTOPSIG==SIGSTOP`；
`detach` 后子进程能正常退出。

### P2 · 寄存器翻译（“把工序单装进带标签的料箱”）

**一句话**：把内核里的寄存器状态，翻译成 Linux 规定的那一小段字节；反过来也行。

**你要写的代码**（几乎只在 `kernel/core/src/arch/x86/ptrace.rs`）：

1. `GETREGSET` + `NT_PRSTATUS`：
   - 复用现成的 `CUserRegsStruct`（27 个 `usize`，正好 216 字节，
     `arch/x86/ptrace.rs:27`），读出来直接拷进用户给的缓冲区；
   - 处理 `struct iovec { base, len }`：`len` 太小怎么办、返回后 `len` 要改成多少。
2. `SETREGSET`：把用户缓冲区反序列化，复用现成的 `apply_to` 校验后写回。
3. `NT_X86_XSTATE` / `NT_FPREGSET`：
   - FPU 状态在 `FpuContext` 里（`ostd/src/arch/x86/cpu/context/mod.rs:582`），
     用 `as_bytes()`（同文件 `:630`）拿到原始 XSAVE 字节；
   - **不需要改 OSTD**，这是好消息。
4. 观察点（可选、最后做）：`POKEUSER` 写 DR0–DR7。
   现在写 DR 会返回 `EOPNOTSUPP`（`arch/x86/ptrace.rs:208`），
   而且 OSTD 的 `UserContext` 里根本没有 DR 字段。
   要做就得改 OSTD（允许，但属于 TCB），**建议放到“未来工作”**。

**为什么你可以不等 P1**：`TRACEME` 这条老路已经能把 tracee 停住
（测试 `read_write_regs.c` 就是这么干的），所以你用 `TRACEME + raise(SIGSTOP)`
就能测 `GETREGSET`，完全不需要 ATTACH。

**你先要搞懂**：`/usr/include/x86_64-linux-gnu/sys/user.h` 里的
`struct user_regs_struct`；`elf.h` 里的 `NT_*`；XSAVE 区域的前 512 字节。
**三个坑**：
1. **不要信用户的 `iov_len`**。固定上限，别按用户给的长度分配内存。
2. `iov_len` 太小 / 不是 216 的倍数时，Linux 返回什么，先打表再实现。
3. `GETREGSET` 也要填 `orig_rax`，不要只填 26 个通用寄存器。
**绝对不要碰**：`ptrace/mod.rs` 的状态机（P1 的地盘）。
**验收**：`GETREGSET(NT_PRSTATUS)` 读出的每个字段都和 `GETREGS` 一致；
`SETREGSET` 改 `rax` 后 `GETREGS` 能看到。

### P3 · 工具与证据（“把能力变成看得见的证据”）

**一句话**：让评委不用读代码，也能相信“这东西真的能用”。

**你要做的事**（一行内核代码都不碰）：

1. **Guest 工具**：给 initramfs 加 `strace`（先）和 `gdb`（后）。
   - 改 `test/initramfs/nix/initramfs.nix:33` 的包列表，并把二进制拷进 `/bin`
     （只加包不够，还要像 `:53` 那样 `cp`）。
   - 目的：能进虚拟机里跑真工具。
2. **契约测试**：每个功能一个 C 文件，放进
   `test/initramfs/src/regression/process/ptrace/`，再接到
   `test/initramfs/src/regression/process/run_test.sh:48`。
   - 你负责“框架 + 接入 + 差分”，功能作者负责写自己那条用例。
   - 测试只写 Linux ABI 期望，不写内核实现细节。
3. **`tools/ptrace-rs`**（创新点 A）：
   - 类型安全包装：`DebugSession<Attached>` 才能 `peek/poke/step`；
     `detach(self)` 消耗 self；`Drop` 兜底。
   - 用 `trybuild` 写“编译失败”的负例（这是最便宜、最有说服力的证据）。
4. **Demo tracer**：一个 C 小程序，输出**strace 兼容格式**，
   再喂给仓库里现成的 `sctrace`（离线模式：`sctrace ptrace.scml --input trace.log`）。
   这样故事是“我们自己内核的 ptrace 驱动我们自己的兼容性判定工具”，
   而不是“我们又写了一个 strace”。
5. **差分测试**：同一段 C 程序在 Linux 和星绽各跑一遍，
   把 `{request, 返回值, errno, wait status}` 规范化后 diff。
6. **文档 + Demo 脚本**：每个阶段结束就写，不要留到最后。

**你先要搞懂**：`man 2 ptrace`、`man 2 wait`；
`strace -e trace=ptrace` 怎么观察别人；`tools/sctrace/README.md`。
**三个坑**：
1. **GDB 可能因为 ptrace 之外的 syscall 缺失而跑不起来**。所以先做我们自己的
   小 tracer（只依赖已有能力），把 GDB 当“锦上添花”，不要让它卡住进度。
2. initramfs 只加包不够，还要把二进制 `cp` 进 `/bin`（`initramfs.nix:53` 有例子）。
3. 测试只写 Linux 的期望值；写成“星绽内部应该怎样”就失去意义了。
**绝对不要碰**：`kernel/` 下的任何 `.rs`。
**验收**：guest 里能跑 `strace -V`；`make run_kernel AUTO_TEST=regression` 里
能看到你新加的用例；差分矩阵有第一版。

---

## 5. 哪些是“全局功能”，必须最后做

这些功能**任何一块没拼上就跑不起来**，所以不要在第一周碰它们：

| 编号 | 全局功能 | 依赖谁 | 为什么必须最后 |
|---|---|---|---|
| **G1** | GDB `attach PID` 全链路 | P1 的 ATTACH/DETACH + P2 的 GETREGS(ET) + P3 的 guest gdb | 缺一个就停不住；GDB 还会踩到 ptrace 之外的 syscall 缺口 |
| **G2** | strace `-p` 全链路 | P1 的 ATTACH/SEIZE + P2 的 GETREGSET + P3 的 guest strace | 工具内部有一堆探测，内核不稳就会误判 |
| **G3** | kselftest `ptrace_syscall_64` 解屏蔽 | P1 的 syscall-stop/wait + P2 的寄存器 | 这是“全链路体检”，不是单点功能 |
| **G4** | 与 Linux 的差分一致性矩阵 | 所有功能 | 没有功能就没有可比的数据 |
| **G5** | 性能数据（attach 延迟、stop→cont 往返） | P1 + P3 | 先正确，再快 |
| **G6** | 创新证据（状态机测试 + 编译失败负例） | P1 的状态机 + P3 的类型库 | 依赖代码定型 |

**结论（按 12/20 倒排）**：W1 做组件；W2 合体 G1/G2；W3 G3/G5 + 文档；
**12/18 代码冻结；12/20 构建完成；12/21–23 只做录屏和提交**。

---

## 6. 三周冲刺（11/28 – 12/20）+ 4 天提交（12/21 – 12/24）

> **硬截止**：**12/20 全部构建完成**；**12/24 全部打磨 + 提交完成**。
> 从 11/28 算起只有 22 天，所以必须砍范围。**先绿，再秀。**

### 6.1 时间表

| 阶段 | 日期 | 目标 | P1 | P2 | P3 | 验收 |
|---|---|---|---|---|---|---|
| **W1** | 11/28–12/04 | 能停住、能读寄存器 | ATTACH/DETACH 最小闭环 + 负向测试 | `GETREGSET`/`SETREGSET` `NT_PRSTATUS` | guest `strace` spike；`attach_basic.c`；设计文档骨架 | attach 停住 + `GETREGSET` 绿 |
| **W2** | 12/05–12/11 | 工具能用 | SEIZE/INTERRUPT（按 strace 需要）；安全负向 | FP/XSTATE（按 GDB 需要）；边界 | GDB/strace demo；差分脚本；`ptrace-rs` | GDB attach+断点+单步+detach；strace `-p` 打印 `openat` |
| **W3** | 12/12–12/18 | 证据 + 冻结 | kselftest；性能微基准 | 修 bug；ABI 文档 | 设计文档；创新负例；视频脚本 | **12/18 功能冻结** |
| **缓冲** | 12/19–12/20 | 构建完成 | 全量回归 + demo 彩排 | 同左 | 同左 | **12/20 构建完成** |
| **提交** | 12/21–12/24 | 打磨提交 | 文档终稿 | 文档终稿 | 录屏 + README + GitLab 镜像 | **12/24 提交** |

### 6.2 砍什么（必须现在决定）

| 做 | 不做 / 降级 |
|---|---|
| ATTACH / DETACH | LISTEN、SYSEMU、GETFPXREGS |
| GETREGSET/SETREGSET `NT_PRSTATUS` | 完整 `NT_X86_XSTATE`（只在 GDB 必须时做） |
| GDB attach + 断点 + 单步 + detach | 硬件观察点（DR0–7）→ 文档写“未来工作”；demo 用软件观察点 |
| strace `-p` 基础（`openat`） | clone 家族事件、`strace -f` |
| 回归 + 负向测试 | 大规模差分（只做 5 个场景） |
| kselftest 尽力 | 审计 procfs（创新 D）→ 砍 |
| 设计文档 + 视频 | 独立的 benchmark 大报告（并进设计文档） |

### 6.3 每个任务的“完成”定义（DoD）

一个任务算完成，必须**同时**有：

1. 代码（PR 合并到 `main`）；
2. 至少 1 个正向 + 1 个负向 C 测试；
3. 设计文档里对应的一节（哪怕 5 行）；
4. 自己的 journal 一条；
5. PR 描述里有验证命令和输出。

### 6.4 如果落后，按这个顺序砍

1. 砍创新：只保留 A-lite（用户态类型库 + 编译失败负例）；
2. 砍 strace：只保 GDB；
3. 砍 kselftest：文档写“部分通过 + 原因”；
4. **绝不砍**：ATTACH/DETACH、GETREGSET、回归、设计文档、视频。

> 每天 21:00 15 分钟站会；每周三、周日各一次集成（合并顺序 P1→P2→P3）。

---

## 7. 防止“各做各的、最后拼不上”的 6 条规矩

1. **契约先行**：任何跨人的函数签名，先写进 [interfaces.md](interfaces.md)，
   再写代码。改签名 = 开 issue + 两个 owner 同意 + 周会宣布。
2. **一人一个日志**：`docs/team/journal/p1.md`、`p2.md`、`p3.md`，
   不共用同一个文件（共用必冲突）。根目录 `PROJECT_JOURNAL.md` 只做索引。
3. **轮转评审**：P1 评 P2 的 PR，P2 评 P3 的，P3 评 P1 的。
   这样每个人都读过别人的代码，信息差自然缩小。
4. **每日站会 + 每周 Demo**：每天 21:00 站会（昨天 / 今天 / 阻塞，各 1 分钟）；
   每周三、周日 Demo（每人 3 分钟，**跑一条命令给大家看**）。
5. **测试即合同**：C 测试只写 Linux ABI 的期望值。
   同一份失败的测试，就是三个人共同的“任务单”。
6. **不跨区改文件**：要改别人的文件，先开 issue 让主人改；
   紧急情况两个人一起看（pair），改完在日志里记一笔。

---

## 8. 第一周每天做什么（11/28 – 12/04）

| 天 | 三个人一起 | P1 | P2 | P3 |
|---|---|---|---|---|
| D1 | 建仓库、clone、读 `man ptrace` | 读 `ptrace/mod.rs` 的 stop/resume | 读 `arch/x86/ptrace.rs` 的 `REG_RULES` | 读 `run_test.sh` + `sctrace/README` |
| D2 | 认领角色、把任务建成 issue | 写 ATTACH 的“找 thread + 门禁” | 写 `NT_PRSTATUS` 序列化 | 在容器里试构建带 strace 的 initramfs |
| D3 | 各自开发 | 接 SIGSTOP，跑通第一次 stop | 接 `PTRACE_GETREGSET` 的 match 分支 | 写 `attach_basic.c`，先在 Linux 上跑 |
| D4 | 各自开发 | 处理“已经停了 / 已经死了”的边界 | 处理 iovec 的 `len` 语义 | 把测试接进 `run_test.sh` |
| D5 | **周会 + Demo** | attach 子进程停住 | `GETREGSET` 与 `GETREGS` 一致 | 回归里出现新用例（可以是红的） |

---

## 9. 现在立刻要做的三件事

1. **队长**：合并 `docs/team-tools` 这个 PR（脚本 + AI 提示词），
   然后按 [ONBOARDING.md](ONBOARDING.md) §10 给队友发消息。
2. **队友**：按 [ONBOARDING.md](ONBOARDING.md) §2 加入仓库，跑 `preflight.sh` 全 ✅。
3. **三个人**：读 `man 2 ptrace` 的 ATTACH/DETACH/GETREGSET 三节，
   在 [interfaces.md](interfaces.md) §7 签名认领，然后**今天**就开 W1 的第一条任务分支。
