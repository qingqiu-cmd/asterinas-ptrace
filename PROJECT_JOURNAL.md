# 项目日志（索引）

> 规则：**每人只写自己的 `docs/team/journal/pN.md`**；本文件只做索引，由 P3 每周更新一次。
> 共用同一个文件会因为同时编辑而天天冲突。
>
> **硬截止：12/20 全部构建完成；12/24 全部提交完成。**

## 索引

| 日期 | 谁 | 模块 | 一句话 | 链接 |
|---|---|---|---|---|
| 2026-11-28 | 全体 | 协作 | 建立三人分工与 Git 工作流 | [README](docs/team/README.md) |
| 2026-11-28 | 全体 | 计划 | 改为 12/20 冲刺 + 12/23 提交 | [SUBMISSION](docs/competition/SUBMISSION.md) |
| 2026-12-15 | 全体 | 计划 | 最终截止改为 12/24（内部 12/23）；12/18 功能冻结、12/19 内核冻结、12/20 全部冻结；可选/创新见 HANDOFF §10/§14 | [HANDOFF](docs/team/HANDOFF.md) |
| 2026-11-29 | P1 | 内核 | ATTACH 分支 + `attach_basic`（待验证） | [p1](docs/team/journal/p1.md) |
| | P1 | 内核 | | [p1](docs/team/journal/p1.md) |
| | P2 | 寄存器 | | [p2](docs/team/journal/p2.md) |
| | P3 | 工具 | | [p3](docs/team/journal/p3.md) |

## 里程碑（按 12/20 倒排）

| 里程碑 | 截止 | 验收命令 / 现象 | 状态 |
|---|---|---|---|
| M0 基线绿 | 11/30 | `make kernel` 成功；ptrace 4 个测试（`ptrace`/`set_options`/`debugger`/`read_write_regs`）全绿 | ✅ 11/28 |
| M1 ATTACH 停住 | 12/02 | 父进程 attach 子进程，`waitpid` 得到 `WSTOPSIG==SIGSTOP` | ✅ 11/29 |
| M2 DETACH 干净 | 12/04 | detach 后子进程正常退出；注入信号能送达 | ✅ #8 |
| M3 GETREGSET | 12/04 | `GETREGSET(NT_PRSTATUS)` 与 `GETREGS` 字段一致 | ✅ #15 |
| M4 GDB 全链路 | 12/10 | guest 内 `gdb -p` 能停住、看寄存器、单步、断点、detach | ✅ #19 |
| M5 strace 全链路 | 12/11 | guest 内 `strace -p` 能打印 `openat` | ✅ |
| M6 kselftest | 12/17 | `x86:ptrace_syscall_64` 从 blocklist 移除并通过（或记录部分通过原因） | 🟡 部分通过（原因见设计 §6.2） |
| M7 证据齐 | 12/18 | 差分矩阵 + 性能表 + 创新负例 + 设计文档 80% + 视频脚本 | ✅ 12/21（差分/性能、A-lite 原型、视频与 README 均已落地） |
| M8 构建完成 | 12/20 | 全量回归 + demo 彩排通过；**代码冻结** | ✅ 12/21（`All regression tests passed.`） |
| M9 提交完成 | 12/24 | 视频 + README 链接 + GitLab 镜像 + 平台提交 | 🟡 视频/README 已就绪；GitLab mirror / 平台提交待办 |

## 已知环境问题（11/28）

- `AUTO_TEST=regression` 曾在 `fs` 的 exfat 挂载处失败（`EINVAL`）。12/21 定位到生成物 `test/initramfs/build/exfat.img` 不是有效 exFAT（内容全 0）；重新 `mkfs.exfat` 后全量回归通过（`All regression tests passed.`）。若再次失败，先检查/重建该生成物，不要删除测试或归因于 ptrace。
- 容器里 Cargo 拉 git 依赖会报 `SSL error`，需要
  `[net] git-fetch-with-cli = true`（已写进 `P1_GUIDE.md` §10）。
- Intel TDX 回归测试会从 GitHub raw 下载 DCAP 源码；已默认关闭
  （`enableTdxTest ? false`），需要时再打开。

## 每次日志的模板

```markdown
## YYYY-MM-DD · P? · 一句话标题

- 目标：
- 改了什么（文件:行号）：
- 怎么验证（命令 + 关键输出）：
- 问题 / 根因：
- 学到的东西：
- 下一步：
```
