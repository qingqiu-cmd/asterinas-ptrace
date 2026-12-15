# P1 接手记录：GETREGSET / SETREGSET 与 FPU（2026-12-15）

> 12/15 我接手了 P2 的 GETREGSET/FPU 收尾。这一页把改动、验证结果、关键判断和阅读顺序放在一起，细节见设计 §4.3、`journal/p2.md`、`experiments/`。

## 1. 为什么接手

`feat/p2-getregset`（P2）自 12/08 起没有新提交，缺测试/文档；`feat/p2-fpu` 叠在它上面。12/15 距 12/20 只剩 5 天，M4（GDB）被 GETREGSET 卡住，我就把 P2 接过来收尾。

## 2. 分支

| 分支 | 内容 | 状态 |
|---|---|---|
| `feat/getregset` | P2 的 4 个提交（rebase 到 main）+ 我的 ABI 修复 + 测试 + 文档 | ✅ 已合并（PR #15，`d8ac15dbf`） |
| `feat/fpu` | FPU 盒子（状态保存/恢复、两个 regset、测试、文档） | ✅ 已合并（PR #16，`b2f3ffd8d`） |

合并顺序：先 `feat/getregset`，再 `feat/fpu`（后者基于前者）。

## 3. GETREGSET 部分（`feat/getregset`）

先做实验再改代码：WSL2 6.6.87.2 实测 `iov_len` 规则（见 `experiments/regset_iovlen.md`）：

- `iov_len` 必须是 8 的倍数，否则 `EINVAL`（100/215/217）；
- 0 合法；短读按长度；超长截断到 regset 大小并写回实际长度。

代码改动（`kernel/core/src/syscall/ptrace.rs`）：

- **保留** `iov_len % 8 != 0 → EINVAL`（P2 原来的检查是对的；我们一度想删，实验推翻了）；
- `216` 硬编码 → `size_of::<CUserRegsStruct>()`；
- 新增 `getregset_basic.c`（25 条断言）：216 读、8/104 短读、100→EINVAL、4096 截断、0 成功、未知 regset→EINVAL、SET 改 rip 读回并恢复、未 trace→ESRCH。

## 4. FPU 部分（`feat/fpu`）

实验（`experiments/regset_fpu.md`）：`NT_FPREGSET` 上限 512；`NT_X86_XSTATE` 大小由 CPU 决定（本机 2688）；同样要求 8 的倍数、0 成功、超长截断。

状态层（`process/posix_thread/ptrace/mod.rs`）：

- `TraceeState` 新增 `fpu_context: Option<FpuContext>`；
- 停：`state.fpu_context = Some(supp.fpu().get())`；
- 继续：`supp.fpu().set(state.fpu_context.take().unwrap())`；
- 被 SIGKILL 打断：和 `user_context` 等一起清 `None`；
- **detach 不要清**：detach 只唤醒 tracee，tracee 会走 `do_ptrace_stop` 的收尾并 `take()` 这份快照；清了会 panic。
- 读取接口：`ptrace_get_fpu_bytes` / `ptrace_set_fpu_bytes` → `TraceeStatus::get_fpu_bytes` / `set_fpu_bytes`（锁内检查 stopped；set 长度超限返回 `EINVAL`）。

syscall 层：GET/SETREGSET 按 `addr` 分支；`NT_FPREGSET` 截到 512；`NT_X86_XSTATE` 用实际大小；统一 8 字节对齐与 `iov_len` 写回。

测试：`getregset_fpu.c`（27 条）：FPREGSET=512、大缓冲截断、XSTATE 实测大小、短读、未对齐 EINVAL、0 成功、SET 往返、非 tracee ESRCH。

## 5. 验证（QEMU，12/15 11:05）

```
test_getregset_fpu    summary: 27 tests passed, 0 tests failed
test_getregset_basic  summary: 25 tests passed, 0 tests failed
test_attach_basic     summary:  7 tests passed, 0 tests failed
test_detach_basic     summary: 35 tests passed, 0 tests failed
test_negative         summary: 16 tests passed, 0 tests failed
```

复现命令（容器里）：

```bash
cd /root/asterinas
make kernel ENABLE_REGRESSION_TEST=true
make run_kernel ENABLE_REGRESSION_TEST=true
# guest 里：cd /test/process && ./ptrace/getregset_fpu ...
```

## 6. 关键判断 / 踩到的坑

1. 对齐检查一开始我以为可以删，理由：Linux 只取 min，8 字节对齐应该不必要。后来在 WSL 上在 iov_len 试了 0、8、100、104、215、216、4096，100 和 215 直接返回 EINVAL，8 和 104 正常，由此确认这个检查是对的。另外在10 行 C 实验加一张表。
2. **detach ≠ SIGKILL 打断**：detach 要把快照留给收尾恢复；只有 SIGKILL 中断分支才清。
3. `216` 写死会掩盖结构体变化；用 `size_of`。
4. `core::mem::size_of` 在 prelude 里已有，写全会触发 `unused-qualifications` 警告。
5. 分支叠放：先合 getregset，再 rebase fpu；否则 PR 会显示两份改动。

## 7. 阅读顺序（学习）

1. `experiments/regset_iovlen.md` → 2. `experiments/regset_fpu.md` →
3. 设计 §4.3（调用链、216 布局、FPU 小节、错误码）→
4. `syscall/ptrace.rs` 的两个分支 → 5. `ptrace/mod.rs` 的 `do_ptrace_stop` →
6. `getregset_basic.c` / `getregset_fpu.c` → 7. `journal/p2.md` 的两条 12/15。

## 8. 怎么在 QEMU 里验证（详细）

### 在容器里准备

```bash
docker start -ai amazing_shockley      # 宿主机
cd /root/asterinas
make kernel ENABLE_REGRESSION_TEST=true
```

- **`ENABLE_REGRESSION_TEST=true` 不能省**：它才把 `/test/process` 打进去；
  少了这一步，客人机里没有测试二进制。
- 只验证编译时 `make kernel` 就够；要跑测试就得带上这个开关。

### 启动客人机

```bash
make run_kernel ENABLE_REGRESSION_TEST=true
```

等出现 `~ #` 提示符后：

```sh
cd /test/process
./ptrace/getregset_fpu
./ptrace/getregset_basic
./ptrace/attach_basic
./ptrace/detach_basic
./ptrace/negative
```

期望输出（12/15 实测）：

```
test_getregset_fpu    summary: 27 tests passed, 0 tests failed
test_getregset_basic  summary: 25 tests passed, 0 tests failed
test_attach_basic     summary:  7 tests passed, 0 tests failed
test_detach_basic     summary: 35 tests passed, 0 tests failed
test_negative         summary: 16 tests passed, 0 tests failed
```

### 退出

- 客人机里 `poweroff -f`；或按 `Ctrl-a` 再按 `X`（QEMU 串口退出键）。
- 回到容器 shell 后 `exit`，回到宿主机。

### 常见问题

| 现象 | 原因 |
|---|---|
| 客人机里 `cd /test/process` 不存在 | 没带 `ENABLE_REGRESSION_TEST=true`，或没重新构建 initramfs |
| `mount: mounting /dev/vdb on /exfat failed` | 与本项目无关，历史已知问题，忽略 |
| 只看到旧测试、没有 getregset_fpu | initramfs 没重新构建：再跑一次带开关的 `make kernel` |
| 手动跑太慢，想自动跑 | 可在客人机里把上面五行写成一个脚本，或用 QEMU 串口把命令 pipe 进去 |

## 9. 还没做

- GDB 端到端（M4）与 strace（M5）；
- kselftest（M6）；
- P1-5 SEIZE / P1-3 断言（P1-3 已写，待合 `feat/p1-invariants`）；
- 观察点（DR0–DR7，stretch）。
