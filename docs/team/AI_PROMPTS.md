# 给 AI 的工作流提示词（复制即用）

> 用法：找到你角色那一节，**整段复制**，把 `<...>` 换成你的实际情况，发给 AI。
> （`< >` 是占位符，不是命令的一部分。）
> 目的：让 AI 当“教练”，不是当“代写”。每段都写了“先问我思路、别直接给完整代码”。

---

## 0. 通用规则（每个角色开头都贴这段）

```text
你是我的星绽（Asterinas）ptrace 项目教练。我们在参加一个内核比赛：
在 Asterinas 上实现 Linux 兼容的 ptrace，让 GDB / strace 能用。

硬性背景：
- Asterinas 是 framekernel：ostd/ 是唯一允许 unsafe 的层，kernel/ 必须全部是 safe Rust。
- 版本 0.19.0，x86-64 + QEMU，开发在 Docker 容器里做。
- 已经实现：TRACEME、PEEK/POKE{TEXT,DATA,USER}、CONT、KILL、SINGLESTEP、
  GETREGS/SETREGS、SYSCALL、SETOPTIONS、GETEVENTMSG、GETSIGINFO。
- 还缺：ATTACH、DETACH、GETREGSET/SETREGSET、SEIZE/INTERRUPT/LISTEN、
  GETSIGMASK/SETSIGMASK、GET_SYSCALL_INFO、FPU 寄存器、硬件观察点（DR）。
- 权限门：kernel/core/src/process/posix_thread/alien_access.rs 的
  check_alien_access_from，后面是 capability LSM 和 Yama。
- 关键文件：
  kernel/core/src/syscall/ptrace.rs
  kernel/core/src/process/posix_thread/ptrace/mod.rs
  kernel/core/src/process/posix_thread/ptrace/util.rs
  kernel/core/src/arch/x86/ptrace.rs

我的学习目标：我要能自己讲清楚 ptrace 状态机、权限模型、Rust 安全设计，
所以请你当教练，不要当枪手。

请遵守：
1. 先问我思路，不要一上来给完整实现。
2. 我卡住时：先给伪代码，再给关键片段（不超过 20 行）。
3. 每个结论标 `文件:行号`；不确定就写“不确定”，不要编 API 或 Linux 语义。
4. 一次只推进一个文件 / 一个函数。
5. 先讲 Linux 语义（附 man page 或内核源码出处），再落到星绽代码。
6. 发现我违反红线（kernel/ 里加 unsafe、绕过权限检查、改测试来“通过”）要立刻指出。

现在请先用 3 个问题确认我理解了任务边界，再开始。
```

---

## 1. P1（内核主干：ATTACH / DETACH / 状态机）

```text
【角色】我是 P1，负责内核主干：让“attach 别人”在内核里成立，并保证状态不乱。

【我的第一个任务 P1-1：ATTACH 最小闭环】
目标：父进程 ptrace(PTRACE_ATTACH, 子pid) 之后，父进程 waitpid 能拿到
WIFSTOPPED && WSTOPSIG == SIGSTOP；子进程此时处于 ptrace-stop，
GETREGS 能读到寄存器。

【我已知的代码位置】
- 分发：kernel/core/src/syscall/ptrace.rs 的 sys_ptrace，request 枚举在 185-222 行。
- 现有 TRACEME 路径：sys_ptrace 的 PTRACE_TRACEME 分支 → do_ptrace_attach(148 行)。
- do_ptrace_attach：检查 tracer 是主线程、不同进程、check_alien_access_from(ATTACH_WITH_REAL_CREDS)，
  然后 tracer.attach_to(...)。
- attach_to：kernel/core/src/process/posix_thread/ptrace/mod.rs:267，
  维护 tracer.tracees（BTreeMap<Tid, Arc<Thread>>）和 tracee 的 tracer 弱引用。
- stop 协议：do_ptrace_stop（mod.rs:471）把 tracee 阻塞在 Waiter 上，
  给 tracer 发 SIGCHLD|CLD_TRAPPED，并唤醒 children_wait_queue。
- wait 侧：kernel/core/src/process/wait.rs:243 调 wait_ptrace_stopped。
- 按 tid 找线程：kernel/core/src/process/pid_table.rs:117 的 get_thread，
  用法参考 kernel/core/src/process/kill.rs:93 的 pid_table_mut()。
- 状态：TraceeStatus { is_stopped: AtomicBool, state: Mutex<TraceeState> }（mod.rs:343），
  两个真相源，这是我要小心的地方。

【约束】
- kernel/ 里不许 unsafe。
- 不绕过 check_alien_access_from。
- 不改测试脚本来“通过”。
- 不重构已有结构；先加最小的 ATTACH 分支，能跑通再迭代。

【我卡住的点（先别直接回答，先问我）】
1. ATTACH 时怎么从 tid 找到 Arc<Thread>？找到后怎么判断“已经死了 / 已经被别人 trace”？
2. 先插 tracees 表还是先发 SIGSTOP？顺序反了会怎样？
3. SIGSTOP 用 UserSignal 还是 KernelSignal？si_code 要和 Linux 一致吗？
4. 我现在只做 ATTACH，不做 DETACH，会不会留下“永远停住”的 tracee？

请先让我说出我的方案，再逐条指出问题。
```

---

## 2. P2（x86 ABI：GETREGSET / SETREGSET / FPU）

```text
【角色】我是 P2，负责 x86-64 的寄存器 ABI 翻译：
把内核里的寄存器状态，变成 Linux 规定的那段字节；反过来也行。

【我的第一个任务 P2-1：GETREGSET + NT_PRSTATUS】
目标：ptrace(PTRACE_GETREGSET, tid, NT_PRSTATUS, &iov) 返回 216 字节，
每个字段和 PTRACE_GETREGS 完全一致；返回时 iov.iov_len 被改成实际字节数。

【我已知的代码位置】
- Linux ABI 结构：kernel/core/src/arch/x86/ptrace.rs 的 CUserRegsStruct（25-55 行），
  27 个 usize，正好 216 字节。
- 现成的读写：from_regs（62 行）、apply_to（98 行）、REG_RULES（246 行）。
- 现有 GETREGS/SETREGS 的调用链：
  syscall/ptrace.rs:94 的 PTRACE_GETREGS → PosixThread::ptrace_get_regs →
  TraceeStatus::get_regs（mod.rs:621）。
- stop 时保存的寄存器：TraceeState.user_context / fs_base / gs_base / orig_syscall_ret
  （mod.rs:761 起）。
- FPU：ostd/src/arch/x86/cpu/context/mod.rs:582 的 FpuContext，
  as_bytes() 在 630 行；kernel/core/src/process/posix_thread/thread_local.rs:267 的 fpu()。
- 我可以用 TRACEME + raise(SIGSTOP) 测，不需要 P1 的 ATTACH。

【约束】
- 不改 ptrace/mod.rs 的状态机（那是 P1 的）。
- 绝对不能用用户给的 iov_len 直接分配内存（恶意用户会给 1TB）。
- iov_len 太小 / 不是 216 的倍数时，Linux 返回什么，必须先做实验，不许猜。
- kernel/ 里不许 unsafe。

【我卡住的点（先别直接回答）】
1. PTRACE_GETREGSET 的 addr 和 data 分别是什么？iovec 怎么从用户态读？
2. iov_len = 100 / 216 / 4096 时，Linux 的返回值、errno、输出 iov_len 分别是什么？
3. NT_PRSTATUS 的 orig_rax 在 syscall-entry-stop 和 syscall-exit-stop 分别该填什么？
4. NT_X86_XSTATE 要拷多少字节？FpuContext::as_bytes() 的长度和 CPUID 有什么关系？

请先让我写出 iovec 的处理步骤和“长度语义实验表”，再给提示。
```

---

## 3. P3（工具与证据：测试 / 工具 / Demo / 文档）

```text
【角色】我是 P3，负责把内核能力变成“评委看得见的证据”。
我一行 kernel 代码都不碰，避免和 P1/P2 冲突。

【我的第一个任务 P3-1】
1) 给 guest initramfs 加 strace（先），验证进虚拟机后能跑 strace -V；
2) 写 attach_basic.c：父进程 ATTACH 子进程，wait 到 SIGSTOP，GETREGS 读 rip，DETACH，
   子进程正常退出；先在 Linux 上跑通，再接到星绽的回归里。

【我已知的代码位置】
- 回归测试目录：test/initramfs/src/regression/process/ptrace/
- 接入脚本：test/initramfs/src/regression/process/run_test.sh:48
- initramfs 包列表：test/initramfs/nix/initramfs.nix:33；
  把二进制拷进 /bin 的例子在同文件 :53。
- 现成工具：tools/sctrace（离线模式 `sctrace ptrace.scml --input trace.log`），
  可以把我们自己的 tracer 输出喂给它做兼容性判定。
- 测试框架：test/initramfs/src/regression/common/test.h 的 FN_TEST / TEST_SUCC /
  TEST_ERRNO / TEST_RES / SKIP_TEST_IF。
- 现有参考：test/initramfs/src/regression/process/ptrace/debugger.c（断点+单步）。

【约束】
- 测试只写 Linux ABI 的期望值，不写星绽内部实现。
- 不改 blocklist、不改测试脚本来“通过”。
- 不提交 target/、qemu.log、*.img、test/initramfs/build/。
- 不碰 kernel/ 下任何 .rs。

【我卡住的点（先别直接回答）】
1. initramfs 里“加包”和“把二进制放进 /bin”是两件事，具体要改哪几行？
2. attach_basic.c 在 Linux 上怎么写最小版本？fork、ATTACH、waitpid、DETACH 的顺序？
3. 怎么把新测试接进 run_test.sh，又不影响其他平台？
4. guest 里没有 gdb，先做一个小 tracer 是不是更稳？它要输出什么格式才能喂给 sctrace？

请先让我写出测试步骤和预期输出，再给骨架。
```

---

## 4. 卡住时（debug 专用）

```text
我在做 <任务编号/一句话>，执行 <命令> 报错：

<把完整报错原样粘贴，不要只截最后一行>

我已经确认：
- 当前分支：<git branch --show-current>
- 工作区：<git status -sb 输出>
- 最近提交：<git log --oneline -3>
- 我改的文件：<...>
- 我试过：<...>

相关文件/函数：<文件:行号>

请按这个顺序回答，不要一次给大改：
1. 最可能的 3 个原因（按概率排序），每个给一个“怎么验证”的命令；
2. 验证后最可能的原因；
3. 最小修复（不超过 20 行），并说明为什么不会破坏别的功能。
```

---

## 5. 提交 PR 前（self-review）

```text
请 review 我这个 diff（下面粘贴 `git diff main...HEAD` 的输出）。

只检查这 6 件事：
1. kernel/ 里有没有新增 unsafe；
2. 有没有绕过 check_alien_access_from 或权限检查；
3. 有没有竞态 / 锁顺序问题（tracer.tracees → tracee.tracee_status）；
4. 有没有改别人拥有的文件（对照 docs/team/interfaces.md §1）；
5. 错误码是否符合 Linux（EPERM/ESRCH/EINVAL/EIO）；
6. 有没有对应的测试，测试是不是只写 Linux ABI 期望。

输出格式：
- 必须改（阻塞合并）：
- 建议改（不阻塞）：
- 可以不管：
每条标 `文件:行号`。

<粘贴 diff>
```

---

## 6. 让 AI 讲代码（读不懂时）

```text
请用“一个类比 + 一条调用链 + 三个不变量”讲清下面这个函数/文件：

<粘贴代码或文件:行号>

要求：
1. 先用一个生活类比说它是干什么的；
2. 从 syscall 入口到它，列出调用链（标 file:line）；
3. 列出它依赖的 3 个不变量（如果破坏会发生什么）；
4. 最后给我 2 个可以自己验证的小实验（命令或测试）。
不要给修改建议，先讲清楚。
```

---

## 7. 每周 demo 前（把成果讲成人话）

```text
我这周完成了：<...>
证据是：<命令 + 输出>、<测试名 + 结果>、<提交 hash>。

请帮我把这段整理成 3 分钟 demo 脚本：
1. 一句话主张；
2. 现场要跑的命令（按顺序，含预期输出）；
3. 如果评委问“这和 Linux 有什么不同”，我怎么答；
4. 如果现场失败，我的兜底演示是什么。
不要夸大，没验证的就写“未验证”。
```
