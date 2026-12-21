# Demo 脚本（内部目标约 5 分钟；赛题未规定硬性时长）

> 目标：不看代码的人，在约 5 分钟内相信“星绽的 ptrace 真的能被 GDB/strace 用”。
> 原则：**每一步都有兜底**；现场失败就切兜底，不要卡住。
> 录屏前把这份脚本从头到尾跑一遍，把实际输出填进“预期”。

---

## 0. 录屏前检查（约 5 分钟）

- [ ] QEMU 能启动：`make run_kernel` 进得去
- [ ] 构建时带 `ENABLE_REGRESSION_TEST=true`（第 4 段要跑 `/test/process/ptrace/negative`）
- [ ] guest 里有 `gdb`、`strace`（`gdb --version` / `strace -V`）
- [ ] guest 里能运行 `ptrace-help --all`
- [ ] guest 里有 `/test/process/ptrace/toolchain_demo.sh`
- [ ] 终端字号 ≥ 18，背景纯色，关掉通知
- [ ] 分辨率 1920×1080，录屏软件 30fps
- [ ] 提前把要跑的命令写在 `demo.sh` 里，避免现场打字
- [ ] 准备一段“如果 GDB 挂了”的备用录屏（我们的 tracer）

---

## 1. 开场（0:00–0:30）

**画面**：标题页 + 一句话。

**旁白**：

> 星绽是一个用 Rust 写的 Linux 兼容内核。GDB 和 strace 都依赖 `ptrace`。
> 我们补上了星绽缺失的 `ATTACH`、`DETACH`、`GETREGSET`，
> 让真实的调试器能在星绽上工作。

**兜底**：如果时间紧，这段可以只留标题 + 一句旁白。

---

## 2. GDB：attach → 断点 → 单步 → 寄存器 → detach（1:00–2:30）

### 2.1 准备目标程序

```sh
# guest 内：/bin/demo 是 initramfs 里预编译好的目标程序（guest 没有 gcc）
/bin/demo &
echo "PID=$!"
```

**预期**：打印 `PID=...`。

### 2.2 attach + 断点

```bash
gdb -q -p <PID>
(gdb) break bump
(gdb) continue
```

**预期**：GDB 停在 `bump`，显示 `Breakpoint 1, bump () at ./demo.c:9`。

### 2.3 看寄存器 / 内存 / 单步

```bash
(gdb) info registers rip rsp
(gdb) x/4i $rip
(gdb) stepi
(gdb) info registers rip
(gdb) detach
(gdb) quit
```

**预期**：`rip` 变化；`detach` 后目标进程继续跑。

### 2.4 兜底

如果 GDB 起不来（缺 syscall / 终端问题）：

- 直接跳到第 3 节的 strace 和工具链演示，不要卡在 GDB；
- `ptrace_tracer` 只演示 syscall 跟踪，不冒充 GDB 的寄存器/单步流程；
- 旁白：“GDB 已经做过完整验收；这里换一条更小的路径，展示同一套 ptrace ABI 的另一项用途。”

---

## 3. strace：跟踪 `openat`（2:30–3:30）

### 3.1 直接跟踪

```sh
# guest 内
strace -e trace=openat -o /tmp/trace.log /bin/cat /etc/hosts
grep -m1 'openat.*"/etc/hosts"' /tmp/trace.log
```

**预期**：看到 `openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3`（flags 以实际为准）。

### 3.2 接 sctrace（宿主机）

把 `trace.log` 拷到宿主机，跑：

```bash
tools/sctrace.sh \
  book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/trace.log
```

> 这里针对 `openat` 使用 `open_and_openat.scml`；
> 真正要判定的是目标程序用到的 syscall 是否被星绽支持。

**预期**：sctrace 输出匹配/未匹配的 syscall 列表。

### 3.3 工具链闭环

如果 `strace -p` 或 `strace` 启动失败，改用自研 tracer：

```sh
# guest 内
cd /test/process/ptrace
./toolchain_demo.sh
```

它会启动 `tracee_openat`，用 `ptrace_tracer -c 2` 抓取 `openat`，并把
strace 兼容日志写到 `/tmp/tracer.log`。把该文件拷到宿主机后：

```bash
tools/sctrace.sh \
  book/src/kernel/linux-compatibility/syscall-flag-coverage/file-and-directory-operations/open_and_openat.scml \
  --input /tmp/tracer.log
```

预期日志包含：

```text
openat(AT_FDCWD, "/etc/hosts", O_RDONLY) = 3
```

旁白：“工具链是同一个闭环，只是生产者从 strace 换成了我们自己的 tracer。”

---

## 4. 安全：非祖先 attach 被拒（3:30–4:15）

```sh
# guest 内
cd /test/process
./ptrace/negative
```

**预期**：最后两行是：

```text
test_negative summary: 24 tests passed, 0 tests failed
test_nonancestor_attach_eperm summary: 7 tests passed, 0 tests failed
```

说明：`test_nonancestor_attach_eperm` 里 target 和 tracer 都降到 uid/gid 1000，
tracer 是 target 的兄弟进程（非祖先），也没有 `CAP_SYS_PTRACE`；capability 门放行后，
Yama scope=1 把这次 attach 拒成 `EPERM`。

再展示：

```bash
grep -rnE '\bunsafe[[:space:]]*\{' kernel/core/src --include=*.rs | wc -l
```

**预期**：`0`（`kernel/core/src/lib.rs` 里还有 `#![deny(unsafe_code)]`）。

---

## 5. 证据与收尾（4:15–5:00）

**画面**：表格。

| 证据 | 结果 |
|---|---|
| 回归测试 | 24 个基线 + N 个新增，全绿 |
| kselftest | `x86:ptrace_syscall_64` 部分通过（测试不在 6.18 构建里，原因见设计 §6.2） |
| 差分 | 5 个场景，X 个一致、Y 个已知差异 |
| 性能 | attach 延迟 / stop→cont 往返（表） |

**旁白**：

> 局限：SEIZE/INTERRUPT、clone 家族事件、硬件观察点（Watchpoint）、LISTEN 还没做，
> 已经写进设计文档的“未来工作”。谢谢。

---

## 6. 录屏后

- [ ] 内部目标约 5 分钟；赛题未规定硬性上限；有字幕/旁白；
- [ ] 上传到可公开访问的位置（B 站/YouTube/网盘直链，按平台要求）；
- [ ] 把链接填进根目录 `README.md` 顶部的“演示视频”；
- [ ] 用无痕窗口点一次链接，确认不需要登录。
