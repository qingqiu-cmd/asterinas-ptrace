# 接口契约（冻结版 v0.1）

> 这个文件是三个人之间的“合同”。**先改合同，再改代码。**
> 不读这个文件就动别人的文件，是团队协作里最常见的翻车方式。

---

## 0. 三条总规则

1. **签名先写在这里，再写代码。** 任何人要改下面的函数名、参数、返回值，
   必须先开一个 issue，@ 另一个 owner，两个人都同意后改这里，再在周会上说一句。
2. **一个文件一个主人。** 见 §1。要改别人的文件，开 issue 让主人改；
   紧急情况两个人一起看，改完在日志里记一笔。
3. **Linux 的行为不许猜。** 拿不准的语义，先写一个 10 行的 C 程序在 Linux 上跑，
   把 `{输入, 返回值, errno, 输出}` 记成一张表，再照表实现。表贴在 PR 里。

---

## 1. 文件所有权

| 文件 / 目录 | 主人 | 别人可以做什么 |
|---|---|---|
| `kernel/core/src/process/posix_thread/ptrace/mod.rs` | **P1** | 只读；需要改就找 P1 |
| `kernel/core/src/process/posix_thread/ptrace/util.rs` | **P1** | 只读 |
| `kernel/core/src/syscall/ptrace.rs` | **P1** | P2 只能动 `GETREGSET`/`SETREGSET` 两个 match 分支和枚举里的两行 |
| `kernel/core/src/process/wait.rs`、`process/signal/mod.rs` | **P1** | 只读（只有 wait/stop 语义需要时才动） |
| `kernel/core/src/arch/x86/ptrace.rs` | **P2** | 只读 |
| `ostd/src/arch/x86/cpu/context/mod.rs` | **P2** | 只在做 DR 观察点时动，且必须先告诉 P1 |
| `test/initramfs/**`（含 `nix/`、`run_test.sh`） | **P3** | 功能作者可以提 PR 加自己的 `.c`，但接入由 P3 做 |
| `tools/ptrace-rs/**`、`tools/trace-demo/**` | **P3** | 只读 |
| `docs/**`、`.github/**` | **P3**（其他人写自己那一节） | 可以提 PR |
| `PROJECT_JOURNAL.md` | **P3** 维护索引 | 每人只写自己的 `journal/pN.md` |

> 为什么 `syscall/ptrace.rs` 是共享的：它是“总开关”，所有 request 都在这里分发。
> P1 加 ATTACH/DETACH 的分支，P2 加 GETREGSET/SETREGSET 的分支，
> 两段代码离得很远，git 一般能自动合并。**但不要动对方的行。**

---

## 2. 接缝 A：P1 ↔ P2（寄存器读写）

这是全项目最重要的一个接缝。**只有两个函数。**

### 2.1 P1 提供（状态层）

```rust
// kernel/core/src/process/posix_thread/ptrace/mod.rs
impl TraceeStatus {
    /// 读出当前 ptrace-stop 的寄存器快照，按 `selector` 序列化进 `buf`。
    /// 返回实际写入的字节数。
    ///
    /// 错误：ESRCH（没停）、EINVAL（selector 不认识 / buf 太小）。
    pub(crate) fn get_regset(&self, selector: u32, buf: &mut [u8]) -> Result<usize>;

    /// 把 `buf` 里的字节反序列化，写回当前 ptrace-stop 的寄存器快照。
    ///
    /// 错误：ESRCH（没停）、EINVAL（selector / 长度不对）、EIO（寄存器值非法）。
    pub(crate) fn set_regset(&self, selector: u32, buf: &[u8]) -> Result<()>;
}
```

P1 在这个函数里做四件事（**不写字节布局**）：

1. `self.state.lock()`；
2. `self.check_ptrace_stopped(&state)?`（现成的，`mod.rs:571`）；
3. 取出 `user_context`、`fs_base`、`gs_base`、`orig_syscall_ret`、`fpu`；
4. 调 P2 的 `arch_ptrace::read_regset(...)` / `write_regset(...)`。

### 2.2 P2 提供（ABI 层）

```rust
// kernel/core/src/arch/x86/ptrace.rs
pub(crate) fn read_regset(
    selector: u32,
    user_context: &UserContext,
    fs_base: FsBase,
    gs_base: GsBase,
    orig_rax: usize,
    fpu: &FpuContext,
    buf: &mut [u8],
) -> Result<usize>;

pub(crate) fn write_regset(
    selector: u32,
    user_context: &mut UserContext,
    fs_base: &mut FsBase,
    gs_base: &mut GsBase,
    orig_rax: &mut usize,
    fpu: &mut FpuContext,
    buf: &[u8],
) -> Result<()>;
```

P2 在这个函数里做三件事：**认 selector、检查长度、按 Linux 字节布局读写**。
**不要在这里加锁、不要查 tracee 状态**——那是 P1 的事。

### 2.3 为什么这样切

- P1 不需要知道 `rax` 在第几个字节；
- P2 不需要知道“tracee 有没有停”；
- 两个人可以同时写，最后只对接两个函数。

### 2.4 FPU 的保存（P1 必须做的一小块）

`do_ptrace_stop` 现在只保存了 `user_context` / `fs_base` / `gs_base`
（`ptrace/mod.rs:488-495`）。P2 要读 FPU，P1 必须**在同一个地方**加上：

```rust
// TraceeState 新增字段
#[cfg(target_arch = "x86_64")]
fpu: Option<FpuContext>,

// do_ptrace_stop 里保存
state.fpu = Some(supp.fpu().get());   // CpuSync::get() 会保证拿到最新值

// do_ptrace_stop 恢复/释放时
supp.fpu().set(state.fpu.take().unwrap());

// detach / 被 SIGKILL 打断时
state.fpu = None;
```

`CpuSync::get()` 的语义在 `kernel/core/src/process/posix_thread/cpu_sync.rs:123`：
它会把 CPU 上的最新值先存回内存再克隆，所以**在 stop 点调用是正确的**。

> 这一步只有 4 行，但它是 P2 能否做 FP 的前置。P1 在 W2 结束前必须落地。

---

## 3. 接缝 B：P2 ↔ P3（Linux ABI 字节）

P3 的 C 测试**只认 Linux 的格式**，不认内核实现。两边必须对齐下面这些。

### 3.1 常量

| 名字 | 值 | 含义 |
|---|---|---|
| `NT_PRSTATUS` | `1` | 通用寄存器 |
| `NT_FPREGSET` | `2` | 传统 FPU 结构 |
| `NT_X86_XSTATE` | `0x202` | XSAVE 区域（GDB 用这个） |

### 3.2 `struct user_regs_struct`（x86-64）

27 个 `unsigned long long`，**216 字节**，顺序是：

```
r15 r14 r13 r12 rbp rbx r11 r10 r9 r8 rax rcx rdx rsi rdi orig_rax
rip cs eflags rsp ss fs_base gs_base ds es fs gs
```

内核里已经有完全对应的 `CUserRegsStruct`（`kernel/core/src/arch/x86/ptrace.rs:27`），
P2 直接复用，不要另写一份。

### 3.3 `struct iovec`

```c
struct iovec {
    void  *iov_base;   // 用户缓冲区地址
    size_t iov_len;    // 缓冲区长度（字节）
};
```

`PTRACE_GETREGSET` 的 `addr` 是 **selector**（`NT_*`），`data` 是 **iovec 指针**。
返回时内核要把 `iov_len` 改成**实际写入的字节数**。

### 3.4 长度语义：不要猜，先做实验

`iov_len` 太小、太大、不是 216 的倍数，Linux 的行为是不一样的。
**P2 的第一个任务**是写一个 10 行 C 程序，在 Linux 上打表：

| 输入 `iov_len` | 返回值 | 输出 `iov_len` | errno |
|---|---|---|---|
| 0 | | | |
| 100 | | | |
| 216 | | | |
| 4096 | | | |

把表贴在 PR 描述里，再照表实现。gVisor 的 `GetRegSetPartialRead` 测的就是这个。

### 3.5 安全红线

**绝对不要**用用户给的 `iov_len` 直接 `Vec::with_capacity` 或 `vec![0; len]`。
用户可以是恶意的，`len = 1TB` 会把内核打爆。
固定上限（例如 4096 字节）的栈上缓冲区，或者 `min(len, MAX)`，二选一。

---

## 4. 测试契约（P3 维护）

每个功能一个 C 文件，放在
`test/initramfs/src/regression/process/ptrace/`，结构：

```c
FN_TEST(attach_basic)
{
    // 1. 准备：fork、TRACEME 或 ATTACH
    // 2. 操作：ptrace(...)
    // 3. 断言：TEST_SUCC / TEST_ERRNO / TEST_RES
}
END_TEST()
```

- 通过 = 进程退出码 0；测试框架会打印结果。
- 新增文件后，要在 `test/initramfs/src/regression/process/run_test.sh` 里加一行
  （x86_64 专属的放进 `if [ "$(uname -m)" = "x86_64" ]` 分支）。
- **测试只写 Linux 的期望值**，例如“attach 后 `waitpid` 应返回 `SIGSTOP`”，
  不要写“星绽的 `TraceeStatus` 应该……”。

### 差分测试（P3）

同一段 C 程序在 Linux 和星绽各跑一遍，输出规范化成一行一条：

```
DIFF|ATTACH|ret=0|errno=0
DIFF|WAIT|status=0x7f|sig=19
DIFF|DETACH|ret=0|errno=0
```

然后 `diff` 两份输出。**差异要分类**：真 bug / 已知差异（如 32 位不支持）/ 语义取舍。
这张表就是文档里的“一致性矩阵”。

---

## 5. 变更流程（改接口时照做）

1. 在 GitHub 开 issue，标题 `interface: <要改什么>`；
2. @ 另一个 owner，写清楚“为什么现在这个签名不够用”；
3. 两个人都同意后，改本文件 + 改代码，**同一个 PR**；
4. 周会上说一句“接口变了，影响谁”；
5. 受影响的人在自己的日志里记一笔。

---

## 6. 禁止事项（碰到就是红线）

- 在 `kernel/` 里写 `unsafe`；
- 绕过 `check_alien_access_from` 做 attach；
- 为了“通过”而改测试脚本、删 `blocklists` 里的条目（要移除必须附 kselftest 证据）；
- 直接 `git push` 到 `main`；
- 提交 `target/`、`qemu.log`、`*.img`、`test/initramfs/build/`；
- 在 PR 里写“应该没问题”“大概能过”——要么贴命令和输出，要么写“未验证”。

---

## 7. 角色签名（认领后填）

| 角色 | 姓名 | GitHub | 认领日期 |
|---|---|---|---|
| P1 内核主干 | | | |
| P2 寄存器翻译 | | | |
| P3 工具与证据 | | | |
