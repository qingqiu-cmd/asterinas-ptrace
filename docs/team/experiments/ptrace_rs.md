# A-lite: ptrace-rs 类型状态实验

## 目标
用 Rust 的类型状态（typestate）模式，把 ptrace 调试会话的“已经 attach”“等待中”“已经 detach”写进类型系统，让非法状态转换（比如 detach 之后再读寄存器）在编译期就报错。

## 实现
- 目录：`tools/ptrace-rs/`
- 核心类型：`DebugSession<Attached>`、`DebugSession<Waiting>`、`DebugSession<Detached>`
- 合法操作：
  - `Attached::wait()` → `Waiting`
  - `Waiting::read_regs()`
  - `Waiting::detach()` → `Detached`（消耗 self）
- `Detached` 上没有 `read_regs` / `wait` / `detach`，所以调用它们会编译失败。

## 验证
```text
$ cd tools/ptrace-rs && cargo test
running 1 test
test tests::positive_attach_wait_read_detach ... ok
test result: ok. 1 passed; 0 failed

Doc-tests ptrace_rs
running 2 tests
test ... compile fail ... ok
test ... compile fail ... ok
test result: ok. 2 passed; 0 failed

## 当前边界（12/20 复核）

- 本提交是类型状态原型：`attach()` / `wait()` / `read_regs()` / `detach()` 只构造状态和返回占位值，尚未调用真实 ptrace 系统调用；
- `cont`、`single_step` 尚未实现；
- 编译失败负例由 `compile_fail` doctest 提供，尚未接入 trybuild；
- 后续：将上述操作接入真实 ptrace，并保留现有类型约束测试。
