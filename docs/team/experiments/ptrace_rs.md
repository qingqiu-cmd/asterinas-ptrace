# A-lite：类型状态化的 ptrace 调试库

## 1. 目标

本实验将 Rust 的类型状态（typestate）模式用于 ptrace 调试会话，把“已附着”“等待停止”“已分离”三个阶段编码进类型系统，并使 attach、wait、寄存器读取、单步、continue 与 detach 调用真实的 x86-64 Linux ptrace 接口。其目的是在类型层面阻止非法状态转换，同时验证该库能够实际操作一个真实子进程。

## 2. 实现

实现位于 `tools/ptrace-rs/`，主要类型为 `DebugSession<Attached>`、`DebugSession<Waiting>` 和 `DebugSession<Detached>`。其状态迁移和可用操作如下：

- `Attached::wait()` 消耗附着状态，等待初始 SIGSTOP，并返回 `Waiting`；
- `Waiting::read_regs()` 调用 `PTRACE_GETREGS` 读取通用寄存器；
- `Waiting::single_step()` 调用 `PTRACE_SINGLESTEP`，等待下一次停止后返回 `Waiting`；
- `Waiting::continue_()` 调用 `PTRACE_CONT`，等待下一次停止后返回 `Waiting`；
- `Waiting::detach()` 调用 `PTRACE_DETACH`，消耗等待状态并返回 `Detached`。

`Attached` 状态不能读取寄存器，`Detached` 状态不能再次读取寄存器、继续或分离，这些约束由类型系统保证。实现通过 `waitpid` 检查子进程是否确实处于停止状态，避免将退出事件误判为可继续的调试状态。

## 3. 验证

在 `tools/ptrace-rs` 目录下执行（开发容器的 Linux x86-64 环境）：

```bash
cargo test -- --nocapture
```

测试包含以下内容：

- `real_attach_step_detach`：fork 子进程，经 pipe 同步后执行 attach → wait → `read_regs` → `single_step` → `detach`，检查真实 PID、非零 RIP 以及单步后的 RIP 变化；
- `real_attach_continue_detach`：覆盖 attach → wait → `continue_` → `detach` 路径；
- 两个 `compile_fail` doctest：分别验证在 `Attached` 与 `Detached` 状态下调用 `read_regs` 会编译失败；
- 两个 `trybuild` UI 负例：以独立编译测试文件重复上述编译失败检查。

本次集成运行的测试结果为：2 个单元测试通过，2 个 doctest 通过，2 个 trybuild UI 负例通过。`cargo fmt --check` 也通过。A-lite 是宿主机用户态库，不在 Asterinas guest 内运行。

## 4. 限制

- 仅面向 x86-64 Linux 用户态，未覆盖 32 位用户态；
- 只覆盖 attach、wait、寄存器读取、单步、continue 与 detach；
- 尚未覆盖 `PTRACE_SEIZE`、`PTRACE_INTERRUPT`、clone 事件、硬件观察点、信号传递与信号掩码；
- 负例由 `compile_fail` doctest 与 `trybuild` UI 测试共同提供；
- 测试以父进程附着子进程的方式运行，测试子进程在结束后由父进程清理。

## 5. 结论

A-lite 已从类型层原型推进为可在 x86-64 Linux 上实际操作真实子进程的类型状态调试库。其类型约束仍能阻止“未附着就读寄存器”“分离后继续操作”等非法状态转换，并保留了明确的适用范围。
