# 项目过程日志

> 本文件记录项目各阶段的主要活动、验证结果与提交状态，是查阅项目进展的总索引。
>
> 关键时间节点：**12/20 完成全部构建；12/24 完成全部提交**。各角色的详细过程记录分别见 `docs/team/journal/p1.md`、`p2.md` 与 `p3.md`。

## 1. 记录约定

本项目采用“分角色记录、统一索引”的方式管理过程资料。各成员分别维护自己的日志，本文件负责汇总阶段、里程碑和最终状态。这样既能保留开发过程，也能避免多人同时修改同一文件造成的冲突。

本文件中的里程碑以可复现的命令或现象作为验收依据。未完成或因环境限制只能部分完成的条目，均如实在状态栏中标注。

## 2. 过程索引

| 日期 | 角色 | 阶段 | 事项 | 记录 |
|---|---|---|---|---|
| 2026-11-28 | 全体 | 协作 | 建立三人分工与 Git 工作流 | — |
| 2026-11-28 | 全体 | 计划 | 调整为 12/20 冲刺、12/23 提交、12/24 最终截止 | — |
| 2026-12-15 | 全体 | 计划 | 明确 12/18 功能冻结、12/19 内核冻结、12/20 全部冻结 | — |
| 2026-11-29 | P1 | 内核 | ATTACH 分支与 `attach_basic` 验证 | [p1](docs/team/journal/p1.md) |
| 2026-12-15 | P2 | 寄存器 | GETREGSET、SETREGSET、FPU 与 iovec 长度语义验证 | [p2](docs/team/journal/p2.md) |
| 2026-12-21 | P3 | A-lite | 完成真实 ptrace 调用与编译失败负例 | [p3](docs/team/journal/p3.md) |
| 2026-12-21 | P1 | A-lite | 集成真实调用、等待状态检查与 `continue_` 测试 | [p1](docs/team/journal/p1.md) |
| 2026-12-21 | P1 | 工具链与证据 | 扩展 `read`、`write`、`close`；增加 trybuild、评审导览与性能波动区间 | [p1](docs/team/journal/p1.md) |
| 2026-12-21 | 全体 | 提交 | 更新演示视频链接、同步 GitLab、提交平台身份材料 | — |
| 2026-12-21 | 全体 | 文档 | 补充 AI 工具使用说明与交互摘要 | [ai-usage](docs/ai-usage.md) |

## 3. 里程碑

| 里程碑 | 截止 | 验收命令或现象 | 状态 |
|---|---|---|---|
| M0 基线通过 | 11/30 | `make kernel` 成功；ptrace 的四个基础测试全部通过 | ✅ 11/28 |
| M1 ATTACH 使目标停止 | 12/02 | 父进程 attach 子进程后，`waitpid` 得到 `WSTOPSIG == SIGSTOP` | ✅ 11/29 |
| M2 DETACH 后正常恢复 | 12/04 | detach 后子进程正常退出，注入的信号能够送达 | ✅ #8 |
| M3 GETREGSET | 12/04 | `GETREGSET(NT_PRSTATUS)` 与 `GETREGS` 的字段一致 | ✅ #15 |
| M4 GDB 全链路 | 12/10 | guest 内 `gdb -p` 可停止目标、读取寄存器、单步、设置断点并 detach | ✅ #19 |
| M5 strace 全链路 | 12/11 | guest 内 `strace -p` 能够打印 `openat` | ✅ |
| M6 kselftest | 12/17 | `x86:ptrace_syscall_64` 从 blocklist 中移除并通过；若不能全部通过，则记录原因 | 🟡 部分通过，原因见设计文档 §6.2 |
| M7 证据就绪 | 12/18 | 差分矩阵、性能表、创新负例、设计文档、视频与 README | ✅ 12/21（差分与性能、A-lite 真实调用与 trybuild 负例、视频和 README 均已完成） |
| M8 构建完成 | 12/20 | 全量回归与演示彩排通过；代码冻结 | ✅ 12/21（`All regression tests passed.`） |
| M9 提交完成 | 12/24 | 视频、README 链接、GitLab 镜像与平台材料提交 | ✅ 12/21（视频链接已更新；GitLab 的 `main` 与 `master` 已同步；平台身份材料上传成功） |

## 4. 环境问题与处理

- 全量回归曾在 `fs` 的 exfat 挂载处返回 `EINVAL`。核查发现 `test/initramfs/build/exfat.img` 的内容全为零，缺少有效 exFAT 文件系统。重新生成该镜像后，全量回归输出 `All regression tests passed.`。该问题属于测试生成物失效，与 ptrace 实现无关。
- 容器内使用 Cargo 拉取 Git 依赖时曾出现 SSL 错误；配置 `[net] git-fetch-with-cli = true` 后恢复正常。
- Intel TDX 回归测试会从 GitHub 下载 DCAP 源码；该项已默认关闭（`enableTdxTest ? false`），需要时再启用。
- 平台 `signup.do` 在接收约 2.4 MB 的参赛材料压缩包时，HTTP/2 请求曾返回 502；改用 HTTP/1.1 并移除 `Expect` 请求头后返回“编辑成功”。回查平台后，`regfile` 已变为 `cas.zip`，下载文件的 SHA-256 与原压缩包一致。该现象说明此前的失败发生在平台或代理层的大文件请求处理，而非文件内容或账号权限。

## 5. 最终状态

截至 2026-12-21：

- 真实工具验收：GDB 17.2 与 strace 7.1 已在 guest 中完成真实调试操作；
- 正确性：24/24 负向用例、7/7 非祖先 `EPERM` 用例与 7/7 Linux 差分对比点均通过；ptrace 测试套件包含 17 个用例、142 条断言；
- A-lite：真实 attach、wait、寄存器读取、单步、continue 与 detach 已接入，2 个真实子进程测试、2 个 `compile_fail` doctest 与 2 个 trybuild 负例通过；
- 工具链：`ptrace_tracer` 默认跟踪 `openat`，使用 `-a` 时扩展到 `read`、`write`、`close`，并由 `sctrace` 完成离线核查；
- 构建与回归：全量回归输出 `All regression tests passed.`；
- 演示与仓库：演示视频链接已写入 README，GitLab 的 `main` 与 `master` 已同步；
- 平台：身份材料已上传，平台返回“编辑成功”。

## 6. 日志记录格式

每次新增日志时，使用下列结构，以保证目标、变更、验证和后续工作均可追溯：

```markdown
## YYYY-MM-DD · P? · 事项

### 目标
...

### 变更
...

### 验证
...

### 问题与原因
...

### 后续
...
```
