# 项目交接 / 新对话上下文

> 生成时间：**2026-12-07 20:30（CST）**
> 用途：把当前对话里的项目记忆压缩成一份文件，供新对话直接接续。
> **不要盲信本文**：新对话第一步先跑 `git log` / `git status` 校验；如果状态变了，以仓库为准。

---

## 0. 新对话先做这 4 件事

1. 读本文件；
2. 跑：
   ```bash
   cd ~/asterinas
   git log --oneline -8
   git status -sb
   git branch -vv
   ```
3. 读这 4 份（按顺序）：
   - `docs/ptrace-design.md` §4.1（ATTACH 设计与踩坑）
   - `docs/team/journal/p1.md`（P1 日志）
   - `docs/team/P1_GUIDE.md`（教材）
   - `docs/team/CODE_TOUR_02.md`（`ptrace/mod.rs` 逐段）
4. 先跟用户确认 **P2/P3 的实际进度**，再做今天的计划。

---

## 0.1 环境拓扑（WSL / 容器 / 编辑器）

```
Windows
├─ 浏览器：DSH Web GUI、GitHub/GitLab 网页
└─ VS Code（WSL Remote）──打开── /home/oscamp/asterinas   ← 改代码、git commit/push
     │
     └─ WSL2 Ubuntu
          └─ Docker 容器 asterinas/dev:0.19.0-20261012
               └─ /root/asterinas  ← 同一个 bind mount；make / run / test
```

- 工作区：宿主机 `/home/oscamp/asterinas`；容器里同一目录是 `/root/asterinas`。
- **改代码 / commit / push 在宿主机（WSL）**；**编译 / 跑 QEMU 在容器**。
- **不要**在容器里 `git commit`：会以 root 身份提交，且生成 root 属主文件。
- 容器 `make` 会生成 root 属主的 `target/`、`test/initramfs/build/`；
  需要时在宿主机执行 `sudo chown -R $USER:$USER /home/oscamp/asterinas`。
- 容器可能已停止：`docker ps -a | grep asterinas` 查；
  `docker start -ai amazing_shockley` 重进，或按 §7 新起。

## 0.2 新对话必须自己发现的事实（不要只信 HANDOFF）

```bash
pwd
git remote -v
git log --oneline -8
git status -sb
git branch -vv
docker ps -a --filter ancestor=asterinas/dev:0.19.0-20261012
```

12/15 的期望：

- `pwd` = `/home/oscamp/asterinas`
- `origin` = GitHub（SSH）；`gitlab` = 比赛 GitLab（HTTPS）；`upstream` = Asterinas
- HEAD = `b06a677dc`（PR #22 之后）
- 主工作区在 `main`、干净；没有 worktree / 待合分支
- 容器可能停着：用 `docker ps -a` 查

如果和上面不一致，**以仓库为准**，并在回复里告诉用户“状态已变化”。

---

## 0.3 提交链路（两张网）

```
VS Code (WSL) --commit--> GitHub origin --PR--> main
                                      │
                                      └─ ./tools/team/mirror.sh
                                              ↓
                                      GitLab main + master
                                              ↓
                                  比赛页面“提交GitLab仓库”（12/24）
```

- **GitHub 是日常工作仓库**：分支 → commit → push origin → PR → Squash merge。
- **GitLab 是官方提交仓库**：只做镜像，不在上面日常开发；只支持 HTTPS。
- **比赛平台** `os.educg.net`：12/24 点“提交GitLab仓库”，把 master 归档。
- README 顶部要放演示视频链接（12/24 前）。

---

## 1. 项目一句话

在**星绽（Asterinas，Rust framekernel）**上实现 Linux 兼容的 `ptrace`，
让 **GDB / strace** 能调试进程；参加操作系统设计赛，
提交到比赛平台的 **GitLab** 仓库。

- 比赛硬截止：**12/20 全部构建完成；12/24 全部提交完成（内部目标 12/23）**。
- 评分：实现 50% + 文档 20% + Demo 20% + 创新 10%。
- 当前日期：**2026-12-15**，距 12/20 还有 **5 天**、距最终 12/24 还有 **9 天**。

---

## 2. 当前状态（截至 2026-12-15）

| 项 | 状态 |
|---|---|
| 本地 `main` | `b06a677dc`（PR #22），与 `origin/main` 同步 |
| GitHub PR | #1–#22 已合并（含 P1-2 #8、P1-4 #14、GETREGSET #15、FPU #16、P1-3 #18、GDB+strace #19、README #20、非祖先用例 #21、M6/文档 #22） |
| GitLab `main`/`master` | 已在 `b06a677dc`（12/15 镜像） |
| **P1-1 ATTACH** | ✅ #6（`attach_basic` 7/7） |
| **P1-2 DETACH** | ✅ #8（`detach_basic` 35/35） |
| **P1-3 状态机不变量** | ✅ #18 |
| **P1-4 负向测试** | ✅ #14（`negative` 16/16）、#21（`nonancestor` 7/7） |
| **P1-5 SEIZE** | ⬜ stretch |
| **P1-6 FPU 保存** | ✅ 随 FPU #16 合入（P1 接手） |
| **P2 GETREGSET/FPU** | ✅ #15、#16（P1 接手完成，`getregset_basic` 25/25、`getregset_fpu` 27/27） |
| **P3 GDB/strace** | ✅ strace 已随 #19 合入；GDB 已调研并实测，见下一行 |
| **M4 GDB** | ✅ `#19`：guest 里 GDB 17.2 的 attach/断点/单步/detach、交互式 `gdb -q -p`、`run` 都通过；录屏待做 |
| **M6 kselftest** | 🟡 部分通过：kselftest 6.18 构建不含 `ptrace_syscall_32/64`（需 32 位支持），原因见设计 §6.2 |
| 工作区 | 主工作区 `main` 干净；没有 worktree；个人文件走本地 exclude |
| 容器 | `amazing_shockley`（`docker ps -a` 确认） |

> **重要**：12/15 晚：最终截止 12/24（内部目标 12/23）；12/18 功能冻结、12/19 内核冻结、
> 12/20 全部代码冻结。#1–#22 已合；M6 记为部分通过（原因见设计 §6.2）。
> 最新计划/可选项目/创新点见 §10、§14。

---

## 3. 三个人的分工与当前现实

| 角色 | 谁 | 任务 | 现状 |
|---|---|---|---|
| P1 内核主干 | `qingqiu-cmd`（用户本人） | ATTACH/DETACH/状态机/SEIZE/kselftest | P1-1 ✅；P1-2 ✅（#8）；P1-4 ✅（#14）；P1-3 待合；12/15 接手 P2，GETREGSET（#15）/FPU（#16）已合 |
| P2 寄存器翻译 | 待确认 | GETREGSET/SETREGSET/FPU | 12/08 后没有新提交；12/15 由 P1 接手完成 |
| P3 工具与证据 | 待确认 | 测试/工具/Demo/文档 | 分支 `docs/p3-*`、`feat/p3-W1D2strace`（只把 strace 加进 initramfs），未合 |

- GitHub Collaborators 已加；比赛 GitLab 只有队长 1 个 Member（决定不加人）。
- P2/P3 的实际进展以远端分支为准，不看文档。

---

## 4. 代码地图（只列相关）

```
kernel/core/src/
├── syscall/ptrace.rs          ← 请求解析/分发；ATTACH 分支在这里
├── syscall/arch/x86.rs:280    ← SYS_PTRACE = 101
├── process/posix_thread/
│   ├── ptrace/mod.rs          ← 状态层：attach_to/set_tracer/stop/resume/detach
│   ├── ptrace/util.rs         ← options/event/wait status 编码
│   └── alien_access.rs        ← 权限门（Linux ptrace_may_access 对应物）
├── arch/x86/ptrace.rs         ← 寄存器 ABI（P2 的地盘）
├── security/lsm/modules/      ← capability.rs / yama.rs
└── vm/vmar/.../access_alien.rs← 跨进程内存（VmIo）

test/initramfs/src/regression/process/ptrace/
├── attach_basic.c             ← P1-1 新测试
├── ptrace.c / set_options.c / debugger.c / read_write_regs.c
└── Makefile                   ← 非 x86 过滤
test/initramfs/src/regression/process/run_test.sh  ← x86 块接入

docs/
├── ptrace-design.md           ← 设计文档（§4.1/4.2 已填，§4.3–4.5 TODO）
├── competition/SUBMISSION.md  ← 提交清单/GitLab 流程
├── competition/DEMO_SCRIPT.md ← 5 分钟视频脚本
└── team/                      ← 分工/教材/契约/日志/沙盒/复盘
```

### ATTACH 调用链（已验证）

```
用户 ptrace(PTRACE_ATTACH, tid, 0, 0)
→ sys_ptrace（syscall/ptrace.rs:21）
  → PTRACE_ATTACH 分支
    → pid_table::pid_table_mut().get_thread(tid)   （pid_table.rs:117）
    → tracee_thread.is_exited()
    → do_ptrace_attach（syscall/ptrace.rs:176）
        → 主线程检查
        → 同进程拒绝
        → check_alien_access_from（capability + Yama）
        → attach_to（ptrace/mod.rs:298）→ set_tracer（:428）
    → enqueue_signal(KernelSignal::new(SIGSTOP))
→ 信号投递 → ptrace_stop（:75）→ do_ptrace_stop（:571）
tracer waitpid → wait_ptrace_stopped（:127 / wait.rs:243）
```

---

## 5. P1-1 已完成的内容与关键结论

### 5.1 代码

`kernel/core/src/syscall/ptrace.rs`：

- 枚举加 `PTRACE_ATTACH = 16`；
- match 分支：
  1. `pid_table` 按 tid 找线程，找不到 `ESRCH`；
  2. `is_exited()` → `ESRCH`；
  3. `do_ptrace_attach`（权限 + 插表）；
  4. `enqueue_signal(KernelSignal::new(SIGSTOP))`。

**顺序**：先登记、再发信号。反过来 tracee 先停，`tracees` 表里还没有它，
`do_ptrace_stop` 取不到 tracer，stop 不被记录，`wait` 找不到。

### 5.2 信号选择（实测）

Linux（WSL2 6.6）实测：

```
status=0x137f sig=19 si_code=128 si_pid=0 si_uid=0
```

`si_code = 128` 是 `SI_KERNEL` → 用 `KernelSignal`，不是 `UserSignal`。
实验代码：`docs/team/experiments/attach_siginfo.c`。

### 5.3 测试

`attach_basic.c`：fork → 子 pause → sleep(1) → ATTACH → waitpid(SIGSTOP) →
GETREGS（rip != 0）→ SIGKILL → waitpid(SIGKILL)。

结果：`test_attach_basic summary: 7 tests passed, 0 tests failed`；
原有 4 个 ptrace 测试保持绿。证据在 `qemu.log`（11/29 21:59）。

### 5.4 真实踩坑（写进设计和日志了）

1. `Error::ESRCH` 应为 `Errno::ESRCH`（类型不匹配）。
2. 漏了 `pid_table` import。
3. `component::parse_metadata!()` 的 `cannot get metadata`：
   编译期嵌套 `cargo metadata` 网络超时；手动跑 rc=0；`CARGO_NET_OFFLINE=true` 可绕过。
4. `vdso.rs` 的 `VDSO_LIBRARY_DIR` 红叉：IDE 在宿主机，没有容器环境变量；不是代码错。
5. `wait` 不会让 tracee 停；停是 `SIGSTOP` + `ptrace_stop` 造成的。

### 5.5 文档

- `docs/ptrace-design.md` §4.1：调用链、顺序、`si_code` 实验、错误码、测试设计、踩坑、局限。
- `docs/team/journal/p1.md`：P1-1 长日志。
- `docs/team/retro/P1-1.md`：闭卷复盘工作表（未提交）。
- `docs/team/CODE_TOUR_02.md`：`ptrace/mod.rs` 逐段讲解。

---

## 6. P1-2 DETACH（已完成并合并，PR #8）

> 12/07 落地、12/08 容器 35/35、PR #8 合入 `2e8c546ca`。
> 代码：`ptrace/mod.rs:159`（tracee 侧 `ptrace_detach`）、`:352`（tracer 侧 `detach_tracee`）、
> `:453`（`detach_tracer_stopped_with`，锁内检查）、`:467`（`detach_locked`）、
> `syscall/ptrace.rs:66`（入口）、`test/initramfs/src/regression/process/ptrace/detach_basic.c`（4 个用例）、
> 设计文档 §4.2、`journal/p1.md` 的 2026-12-07 条目。
> 下面的“缺口/5 问”保留为历史记录；下一个任务是 **P2 GETREGSET**。

**目标**：attach → wait(SIGSTOP) → DETACH → tracee 继续跑/正常退出；
可选注入信号；非法状态返回正确 errno。

### 已确认的缺口（设计时要想清楚）

1. **从 `tracees` 表移除**：现在只有 `clear_tracees`（tracer 退出时）会清；
   DETACH 需要一个“从表里移除单个 tracee”的方法。
2. **`detach_tracer_with` 的回调是 `&TraceeState`**（不可变），
   不能在回调里 `state.signal.inject(...)`；需要 `&mut` 或新函数。
3. 锁顺序：`tracer.tracees` → `tracee.tracee_status`。
4. 信号不能丢：detach 时注入的信号要在 tracee 恢复后送达。
5. detach 后 tracee 要继续跑（`is_stopped=false` + `wake_signalled_waker`）。

### 建议的 5 问设计（先让用户填，不要直接给代码）

| 问题 | 提示 |
|---|---|
| 用户看到什么 | `ptrace(DETACH, tid, 0, sig)` 的返回值/errno |
| 状态怎么变 | `stopped → ?`；`running → ?`；`exited → ?` |
| 数据归谁 | `tracees` 表、`TraceeStatus`、`state.signal` |
| 复用 | `get_tracee`、`check_ptrace_stopped`、`resume`、`wake_signalled_waker` |
| 缺口 | 移除单个 tracee；注入信号的回调 |
| 测试 | attach→wait→detach→child 退出；带信号 detach；running detach→ESRCH |
| 风险 | 锁顺序、信号丢失、map 残留、重复 detach |

---

## 7. 构建与测试环境

### 容器

镜像：`asterinas/dev:0.19.0-20261012`。
可能存在的常驻容器：`amazing_shockley`（当前 `docker ps` 没显示运行）。

```bash
# 如果容器还在
docker start -ai amazing_shockley

# 或者新起一个
docker run -it --name asterinas-dev --privileged --network=host -v /dev:/dev \
  -v /home/oscamp/asterinas:/root/asterinas \
  asterinas/dev:0.19.0-20261012
```

容器内 Cargo 需要：

```bash
mkdir -p ~/.cargo
printf '[net]\ngit-fetch-with-cli = true\n' > ~/.cargo/config.toml
```

### 构建 / 测试

```bash
cd /root/asterinas
make kernel
make run_kernel ENABLE_REGRESSION_TEST=true
```

guest 里：

```sh
cd /test/process/ptrace
./attach_basic
./ptrace
./set_options
./debugger
./read_write_regs
```

### 已知问题

| 问题 | 处理 |
|---|---|
| 完整 `AUTO_TEST=regression` 在 fs/exfat 挂载处 EINVAL | 与项目无关；ptrace 测试单独跑 |
| Intel TDX 测试拉 GitHub raw DCAP | 已默认关闭（`enableTdxTest ? false`） |
| Cargo git 依赖 `SSL error` | `[net] git-fetch-with-cli = true` |
| `parse_metadata!` 偶发 `cannot get metadata` | 网络抖动；重试 / `CARGO_NET_OFFLINE=true` |
| `VDSO_LIBRARY_DIR` IDE 红叉 | 宿主机没有容器环境；不影响 `make` |
| 编辑器单文件满屏红叉 | 用 `code .` 打开文件夹；以容器 `make` 为准 |

---

## 8. Git / GitLab / 提交

- GitHub：`git@github.com:qingqiu-cmd/asterinas-ptrace.git`（日常开发）
- GitLab：`https://gitlab.eduxiji.net/T2026193599912773/project3331747-420670.git`（官方提交）
  - 只支持 HTTPS；`main` 和 `master` 都要推；
  - 平台按 **master** 归档；
  - 12/24 在比赛页面点 **“提交GitLab仓库”**。
- 本地 `pre-push` 钩子只拦 **GitHub 的 main**；GitLab 放行。
- 比赛平台：`https://os.educg.net`；项目名 `asterinasptrace-hfut`；
  队伍 `CAS大法好队`，队伍 ID `T2026193599912773`。
- 提交清单：`docs/competition/SUBMISSION.md`；
  README 顶部已有“比赛作品”区块（视频链接 12/24 前补）。
- 设计文档要求：思路、模块设计、创新、测试+对比、性能、复现。
- 演示视频：5 分钟，上传后把链接写进 README。

---

### 8.1 日常 GitHub 提交（在 WSL 宿主机）

```bash
cd ~/asterinas
git switch main
git pull --ff-only
git switch -c feat/p1-detach

# 改代码 / 测试 / 文档
git status
git add <files>
git commit -m "feat(ptrace): implement PTRACE_DETACH"

git push -u origin feat/p1-detach
# GitHub 网页：Compare & pull request -> Squash and merge -> Delete branch

git switch main
git pull --ff-only
git branch -d feat/p1-detach

# 镜像到比赛 GitLab
./tools/team/mirror.sh
```

- 本地 `pre-push` 钩子只拦 **GitHub 的 main**；GitLab 的 main/master 放行。
- `mirror.sh` 要求工作区干净（**未跟踪文件也会挡**）；要么先提交，要么手动：
  `git push gitlab main:master && git push gitlab main:main`。
- GitLab 只支持 HTTPS；用户名 `T2026193599912773` + 平台密码。


## 9. 工作方式（用户的学习目标）

我想要的是：**能独立设计模块，而不是等 AI 给清单。**

### 固定 5 问（每个新功能先填）

1. 用户看到什么？（参数/返回值/errno）
2. 状态怎么变？（前/后；非法边→errno）
3. 数据归谁管？（tracer 表/tracee 状态/arch/内存）
4. 有哪些现成函数可复用？
5. 用什么测试证明？（正向+负向）

### 分层检查表

```
入口层 → 权限层 → 状态层 → 架构层 → 内存层 → 测试层 → 文档层
```

### 协作规则

- 不要一上来给完整实现；先让我填 5 问表。
- 卡住 15 分钟以上再给伪代码/关键片段。
- 一次只推进一个文件/接口。
- 结论标 `file:line`；不确定写“不确定”，不要编 API。
- `kernel/` 不许 `unsafe`；不绕过 `check_alien_access_from`；
  不改测试/blocklist 来“通过”。
- 每个任务：代码 + 测试 + 设计 § + journal + PR。

### 里程碑（截至 12/07 已逾期/临近）

| 里程碑 | 原定 | 状态 |
|---|---|---|
| M0 基线绿 | 11/30 | ✅ 11/28 |
| M1 ATTACH | 12/02 | ✅ 11/29 |
| M2 DETACH | 12/04 | ⬜ **逾期** |
| M3 GETREGSET | 12/04 | ⬜ **逾期** |
| M4 GDB 全链路 | 12/10 | ⬜ 临近 |
| M5 strace 全链路 | 12/11 | ⬜ 临近 |
| M6 kselftest | 12/17 | ⬜ |
| M7 证据齐 | 12/18 | ⬜ |
| M8 构建完成 | 12/20 | ⬜ |
| M9 提交完成 | 12/24 | ⬜ |

---

## 10. 最新计划与决策（2026-12-15 晚，新对话先看这里）

- 最终截止：**12/24**；**内部目标 12/23**；12/20 仍作为“全部构建/回归/彩排”的安全线。
- 冻结：**12/18 功能冻结**（不再加新功能）；**12/19 内核冻结**；**12/20 全部代码冻结**。
- 必做（按优先级）：
  1. 设计文档 §3/§4.4/§5/§6.3/§7/§8；
  2. 性能 3 指标 + 与 Linux 的差分矩阵；
  3. M5 的 `strace -p openat` 证据；
  4. 全量 `AUTO_TEST=regression` 的 fs/exfat 问题（修或写原因）；
  5. P3 文档分支合并、`commit-history.txt` 导出、`PROJECT_JOURNAL.md` 状态；
  6. 5 分钟 demo 视频、README 视频/队伍信息；
  7. 最终 GitLab mirror / 平台提交。
- 可选（按推荐）：`tools/ptrace-rs` A-lite + trybuild 编译失败负例；GETSIGMASK/SETSIGMASK；非主线程 tracer 测试；有余力 GET_SYSCALL_INFO。
- 不做（写进局限/未来工作）：SEIZE/INTERRUPT、clone 家族事件、硬件观察点、scope=3 主动测试。
- 质量底线：不为通过改测试/blocklist；每个结论有证据；不捏造完成度。
- 给评委的“不同”：`README.md` 的“创新点与我们的不同”、设计 §8。
- 复现/演示：`docs/competition/DEMO_SCRIPT.md`、`docs/team/NOTES_GDB.md`、`docs/team/journal/p1.md`。

如果时间不够，先保：**核心回归 + 设计文档 + 视频**；创新可以降级为“设计 + 下一步”，但要写清楚。

---

## 11. 新对话第一小时做什么

1. 读本文件（§2、§10）+ `docs/team/NOTES_GDB.md` + `docs/ptrace-design.md` 的 §4.3/§6.2；
2. `git log/status`、`git worktree list` 校验；
3. 看 #20/#21/#22 是否已合、M6 结论（设计 §6.2）、工作区是否干净；
4. 15 分钟闭卷复盘（调用链 + 状态机 + 5 问表），不要 90 分钟；
5. 下一件事：设计 §3/§4.4/§5；然后性能/差分；可选 A-lite。

---

## 12. 直接给新对话的提示词（复制即用）

```text
你是我的星绽（Asterinas）ptrace 项目教练 + 架构师。
先读 docs/team/HANDOFF.md（2026-12-15 的项目记忆），特别是 §0.1 环境拓扑、
§0.2 发现命令、§2 当前状态、§7 构建环境、§8 提交链路、§10 最新计划、§14 决策/创新点。
再跑 pwd / git remote -v / git log --oneline -8 / git status -sb / git worktree list / docker ps -a 校验，
不要盲信文档；如果和 HANDOFF 不一致，以仓库为准并告诉我。

项目：在星绽上实现 Linux 兼容的 ptrace，让 GDB/strace 能用；
比赛 12/20 全部构建完成、12/24 提交完成（内部目标 12/23）。当前 12/15（以实际日期为准），距 12/20 约 5 天。
当前：P1-1/2/3/4 已合（#18）；GETREGSET #15、FPU #16、GDB+strace #19、非祖先用例 #21、文档 #20/#22 已合；
M6 kselftest 部分通过（原因见设计 §6.2）。最新计划/可选项目/创新点见 §10、§14。

我的目标：学会独立设计模块，不是让你代写。
工作方式：
1. 先让我用“5 个问题”填设计表（用户视角/状态迁移/数据归属/可复用函数/测试/缺口/风险），
   不要先给模块清单；
2. 我卡住 15 分钟以上，你再给伪代码或关键片段；
3. 你负责挑错、补边界、给最小提示；我写关键代码，你写样板/测试；
4. 一次只推进一个文件/接口；
5. 结论标 file:line；不确定就写“不确定”，不要编 API；
6. kernel/ 不许 unsafe；不绕过 check_alien_access_from / check_ptrace_stopped；
   不改测试/blocklist 来“通过”。
7. 回复格式：结论 → 依据（文件:行号）→ 下一步 → 需要我确认的问题；
   涉及权衡时给 2-3 个选项 + 推荐，不要只给一个答案。

现在第一步：
- 读 HANDOFF、docs/ptrace-design.md §4.3/§6.2、docs/team/journal/p1.md；
- 告诉我当前状态，以及按 12/24 截止今天最该做的 3 件事；
- 按 §10 的最新计划推进；下一件事优先设计 §3/§4.4/§5 + 性能/差分。
```

---

## 13. 关键文件索引

| 文件 | 用途 |
|---|---|
| `docs/team/HANDOFF.md` | 本文件 |
| `README.md` | 提交用说明 + “创新点与我们的不同” |
| `docs/ptrace-design.md` | 设计文档（§4.1–4.6 有内容；§3/§4.4/§5–§8 待补） |
| `docs/team/P1_GUIDE.md` | P1 教材（OS 基础、读代码路线） |
| `docs/team/CODE_TOUR_02.md` | `ptrace/mod.rs` 逐段讲解 |
| `docs/team/CODE_TOUR_02_SIMPLE.md` / `DEEP_DIVE.md` / `GLOSSARY.md` | 学习笔记 |
| `docs/team/journal/p1.md` | P1 日志（P1-1/2/4） |
| `docs/team/NOTES_GETREGSET_FPU.md` | 12/15 接手 GETREGSET/FPU 的汇总 |
| `docs/team/NOTES_GDB.md` | 12/15 GDB 进 guest 的调研/实测记录 |
| `docs/team/experiments/` | iov_len、FPU、attach 的实测 |
| `docs/team/retro/P1-1.md` | 闭卷复盘工作表 |
| `docs/team/interfaces.md` | 接口契约/文件所有权 |
| `docs/team/ONBOARDING.md` / `CHEATSHEET.md` / `git-workflow.md` | 团队流程 |
| `docs/team/AI_PROMPTS.md` | P1/P2/P3/debug/review 提示词 |
| `docs/competition/SUBMISSION.md` | 提交清单/GitLab 流程 |
| `docs/competition/DEMO_SCRIPT.md` | 5 分钟视频脚本 |
| `PROJECT_JOURNAL.md` | 里程碑/已知问题 |

---

## 14. 12/15 晚决策：可选项目、创新点与“跟别人不一样”

- **最终截止 12/24，内部 12/23**；12/18 功能冻结、12/19 内核冻结、12/20 全部代码冻结。
- **可选项目（按推荐）**：A-lite `tools/ptrace-rs` + trybuild 编译失败负例；GETSIGMASK/SETSIGMASK；非主线程 tracer 测试；有余力 GET_SYSCALL_INFO。**不做**：SEIZE/INTERRUPT、clone 事件、硬件观察点、scope=3 主动测试。
- **我们跟别人不同（给评委）**：
  1. 用真实 GDB 17.2 / strace 7.1 在 guest 里验收，不用 QEMU gdbstub 代替；
  2. 状态机不变量 I1–I5 + 负向测试（16/16 + 7/7）+ 17 个 ptrace 用例/142 条断言；
  3. 类型状态化用户态调试库 A-lite（计划 12/17–12/18 落地）；Linux 差分 + 性能（计划 12/16–12/19 落地）；
  4. 设计/实验/日志/复现都可查（设计 §3–§8、NOTES_GDB、journal）。
- 更详细的对外说明在 `README.md` 的“创新点与我们的不同”。
- 复现命令：容器里 `make kernel ENABLE_REGRESSION_TEST=true`、`make run_kernel ENABLE_REGRESSION_TEST=true`；guest 里见 `docs/competition/DEMO_SCRIPT.md` 和 `docs/team/NOTES_GDB.md`。
