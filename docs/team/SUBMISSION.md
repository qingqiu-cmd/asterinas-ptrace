# 比赛提交清单

> **硬性截止：12/20 全部构建完成；12/24 全部提交完成（内部目标 12/23）。**
>
> 12/15 晚间更新：最终截止 12/24，内部目标 12/23；代码冻结安排见 `docs/team/HANDOFF.md` §10/§14。
> 官方平台：<https://os.educg.net>
> 本文件依据赛题截图整理；平台如有更新，以平台通知为准。

---

## 1. 关键日期

| 日期 | 事项 | 负责人 |
|---|---|---|
| 11/30 | M0 基线通过（`make kernel` + 回归） | P1 |
| 12/02 | M1 ATTACH 使目标停止 | P1 |
| 12/04 | M2 DETACH + M3 GETREGSET | P1 + P2 |
| 12/10 | M4 GDB 全链路 | P1 + P2 + P3 |
| 12/11 | M5 strace `-p` 全链路 | P1 + P2 + P3 |
| 12/17 | M6 kselftest（或记录部分通过的原因） | P1 |
| **12/18** | **功能冻结**：不再加新功能；12/19 内核冻结；12/20 全部代码冻结 | 全体 |
| **12/20** | **全部构建完成**：全量回归 + 演示彩排 | 全体 |
| **12/21–12/24** | 录屏、README、GitLab 镜像、平台提交 | P1 主责 |

---

## 2. 提交位置（重要）

赛题要求：**在 GitLab 项目内开发，并通过 GitLab 项目链接提交评测**。
最终代码必须存放于**平台自动创建的 GitLab 仓库**，而非本项目的 GitHub 仓库。

### 2.0 两个平台的分工（避免每天向两边推送）

| 平台 | 角色 | 用途 | 操作人 |
|---|---|---|---|
| **GitHub** `qingqiu-cmd/asterinas-ptrace` | 日常开发仓库 | 创建分支、PR、评审、运行测试、记录日志 | 三人每日 |
| **比赛 GitLab** `.../asterinasptrace-hfut` | **官方提交仓库** | 归档、评测、评委审阅 | 队长在里程碑执行镜像 |
| **比赛平台** `os.educg.net` | 提交入口 | 填写仓库地址；若页面提供提交/归档入口则执行归档 | 队长 12/24 |

- 两个平台**不互通**，也没有自动同步；`git push` 是唯一的传输途径。
- 同一份 commit 推送到两边后，**hash 相同、作者相同、历史相同**。
- **不要**在 GitLab 上日常创建分支或 PR，否则两边历史分叉，合并成本较高。
- 镜像操作使用 `./tools/team/mirror.sh`（推 `main → master` + `main`）。
- 不应等到最后才推送：至少应在 12/13、12/18、12/20、12/24 各推送一次。
  （一次性执行 `git push` 同样会携带完整历史，但风险集中；若未同步到 GitLab，平台将看不到更新。）

> **平台页面实测（11/28）**
>
> - 平台项目 `project3331747`（Project ID `47845`）为 **0 Commit / 0 Branch / 1 Member**；
> - **代码推送与拉取仅支持 HTTPS，不支持 SSH**；
> - 平台按 **`master` 分支**归档（“将 GitLab 项目 master 分支归档至教学平台”）；
> - 当前比赛页面未提供独立的“提交GitLab仓库”按钮；按官方指南，代码推送至 GitLab 即可。若页面出现提交/归档入口，再按提示操作；
> - 若平台要求提交仓库地址，仅填写该地址，**不要添加多余字符**。

### 2.1 进入 GitLab（队长操作，5 分钟）

1. 在比赛页面点击项目名 `project3331747`；
2. 进入 GitLab 登录页：**账号 = 队伍 ID / 平台账号**，**密码 = 通过右上角“修改密码”设置的新密码**；
3. 登录后可见空仓库（0 commits）。

> 账号形式如下：`T2026193599912773`（比赛平台“个人信息”中的**用户名**，
> 也是 `T2026193599912773@eduxiji.net` 的前缀）。
>
> **队长可以使用队伍 ID 注册 GitLab**：项目 URL 的 namespace 即为队伍 ID，
> 表明操作者为该项目的 Owner。**不要另行注册第二个账号**。
> 但**队友必须使用个人账号**（course.educg.net → GitLab），不要三人共用队伍 ID，
> 否则无法区分提交记录的作者。
> 若登录框明确要求邮箱，则填写 `T2026193599912773@eduxiji.net`。
> 该账号**不是**队名 `CAS大法好队`，也**不是** GitHub 账号。
>
> 若登录失败：先在比赛平台右上角通过 **“修改密码”** 重置一次，再用新密码登录 GitLab。

### 2.2 先改名，再获取 URL（顺序重要）

1. 将 GitLab 左侧 **Settings → General → Project name** 改为 `asterinasptrace-hfut`；
2. **Project description** 填写：`高校名称，队伍ID，队伍名，选题方向，项目名称`；
3. **Visibility**：赛题要求公开代码和文档；若当前为 Private，
   按平台要求改为 **Public**（不确定时先询问组委会，不要自行更改）；
4. 保存后，点击右上角蓝色 **Clone** → **Clone with HTTPS**，复制 URL；
5. 填入下表。

> 需注意 GitLab 中存在两个不同对象：
> - **Project name**（Settings → General）：页面标题显示的名称，将其改为 `asterinasptrace-hfut` 即修改此项；
> - **Project path / slug**（Settings → General → Advanced → Change path）：URL 中的
>   `project3331747-420670`。
>
> 比赛要求修改的是**项目名称**，不是 URL。因此：
> **只修改 Project name，不要修改 path**——修改 path 后反而需要重新配置 remote。
> 若只修改 name 后发现 URL 未变，属于**正常现象**，并非修改未生效。
>
> 此外：**比赛平台页面**上的 `project3331747` 是平台内部项目名，
> **不会**随 GitLab 改名而变化；应以 GitLab 页面左上角标题为准。
>
> **改名成功的判定标准**：项目主页 H1 变为 `asterinasptrace-hfut`，并出现绿色
> “Project was successfully updated”。若 H1 未变：
> 1) 确认点击的是页面底部的 **Save changes**（不是 Web IDE 的 Commit changes）；
> 2) 确认操作者角色为 Maintainer/Owner（在 **Manage → Members** 中查看）；
> 3) 名称使用 ASCII（如 `ptrace-asterinas`），避开特殊字符。

| 项 | 值 |
|---|---|
| GitLab URL（HTTPS） | 以 **Code → Clone with HTTPS** 为准（改名后 URL 可能变化） |
| Clone URL（带 `.git`） | 同上，复制时确认结尾是 `.git` |
| 项目 ID | `47845` |
| 平台项目名 | `project3331747-420670` → 显示名改为 `asterinasptrace-hfut`（**URL 不变**） |
| 队伍 ID / GitLab 账号 | `T2026193599912773` |
| 队伍名 | `CAS大法好队` |
| 高校名称 | 合肥工业大学 |
| 选题方向 | 面向Rust OS的进程调试能力构建 |

### 2.3 将队友加入 GitLab（不是 GitHub）

平台项目当前仅有 **1 Member**，说明队友尚未加入。

1. 队友先注册：<https://course.educg.net/sv2/indexexp/contest/index.jsp>；
2. 点击顶部导航中的 **GitLab**，平台会自动创建 GitLab 账号；

> **不要**让队友直接前往 `gitlab.eduxiji.net` 注册——
> 比赛 GitLab 的**公开注册已关闭**，会提示“注册功能已经关闭”。
> 正确入口是**比赛平台**：先在平台登录，再从平台进入 GitLab，
> 平台会自动为队友创建账号。
>
> **在 GitLab 中搜索不到队友时**：先确认其能使用该用户名**登录** `https://gitlab.eduxiji.net`。
> 若只能登录 `course.educg.net`，说明其仅有课程平台账号，
> **尚未创建 GitLab 账号**——应让其登录课程平台后点击一次顶部 **GitLab**。
> 创建完成后，让对方打开右上角头像 → **View profile**，将地址栏中的
> `https://gitlab.eduxiji.net/<用户名>` 发送给队长，再使用该精确用户名邀请。
3. 队长在 GitLab 项目中进入 **Manage → Members → Invite members**；
   - 用户名输入框**支持多选**：输入两位队友的用户名/邮箱，逐个选中后**一次 Invite**；
   - 角色选择 **Developer**（可查看代码、可推送；若仅需查看，选择 Reporter）；
4. 确认 Members 数量变为 3。

> **无法**一键邀请“整个比赛队伍”：比赛平台的队伍名单与 GitLab 成员名单是两套独立数据，
> 平台不会自动同步。可行的做法是在同一弹窗中多选两位成员。
> 也不建议为此创建 GitLab Group 或迁移项目——时间不足，且会改变 URL。

> GitHub 的 Collaborators 与 GitLab 的 Members 是**两套**独立机制，互不相通。

### 2.4 本地添加远端并推送（HTTPS）

```bash
cd ~/asterinas

# 第一次：加远端（URL 用 2.2 复制的 HTTPS 地址）
git remote add gitlab https://<GitLab 主机>/<命名空间>/<项目>.git

# 已有远端就改 URL：
# git remote set-url gitlab https://...

# 先推 master（空仓库第一次推的分支会成为默认分支；平台按 master 归档）
git push gitlab main:master
# 再推 main
git push gitlab main:main
```

- 用户名：**队伍 ID / 平台账号**；密码：**重置后的密码**；
- 若希望减少凭据输入次数，可执行 `git config --global credential.helper store`
  （凭据以明文存于 `~/.git-credentials`，比赛机器可接受；**不要提交该文件**）；
- 本地 `pre-push` 钩子**仅拦截 GitHub（`origin`）的 `main`**；
  推送到 GitLab 的 `main` / `master` 放行（2026-11-28 已调整）；
- 平台按 **`master`** 归档，因此 **`master` 必须存在且为最新**；
- 在 GitLab **Settings → Repository → Default branch** 将默认分支设为 `master`
  （或至少保证每次镜像都推送 `main:master`）。

**常见报错**：

| 报错 | 原因 | 解决 |
|---|---|---|
| `Authentication failed` | 账号或密码错误 | 使用队伍 ID + 重置后的密码；若启用 2FA，则使用 PAT 作为密码 |
| `Repository not found` | URL 错误或没有权限 | 重新 Clone；确认是项目 Member |
| `non-fast-forward` | 平台仓库存在初始提交 | **仅首次**可 `git push gitlab main:master --force` |
| `You are not allowed to push` | 角色权限不足 | 请队长设置为 Developer / Maintainer |

### 2.4.1 推送被拒：`LFS objects are missing`

现象如下：

```
remote: GitLab: LFS objects are missing. Ensure LFS is properly set up ...
! [remote rejected]     main -> master (pre-receive hook declined)
```

原因：Asterinas 的**旧历史**中包含 Git LFS 指针，而本地没有 LFS 对象；
当前代码（HEAD）中已无 LFS 文件。认证与上传均已成功，拒绝来自服务器的 LFS 检查。

**办法 A：关闭项目的 Git LFS（保留完整历史，优先尝试）**

GitLab → **Settings → General → Visibility, project features, permissions**
→ 找到 **Git LFS** → 关闭 → **Save changes** → 重新推送。

> 当前代码中没有 LFS 文件，关闭该功能不影响当前代码；历史中的旧图片会变成指针文本，但无人查看。

**办法 B：推送“干净快照”（不含上游历史，可确保通过）**

```bash
./tools/team/gitlab-snapshot.sh "snapshot: $(date +%F)"
```

- 仅包含当前文件，不含旧的 LFS 指针；
- 不切换分支，也不修改工作树；
- 历史为线性的里程碑快照；此后每次里程碑均执行一次；
- 注意：使用快照后，`mirror.sh` 不再适用（两边历史无关联），应统一使用该脚本。

> **不要**使用 `git switch --orphan`——它会清空工作区（实测）。
> 该脚本使用 `git commit-tree`，是安全的。

**办法 C（不推荐）：安装 git-lfs 以拉取全部历史**

可能需要数百 MB，且旧对象可能已从上游删除；在 22 天的周期内不值得冒险。

### 2.5 提交与归档（按平台当前入口）

1. 执行最后一次 `git push gitlab main:master`，并确认 `main` 与 `master` 一致；
2. 返回比赛页面。当前页面未提供独立的“提交GitLab仓库”按钮；按官方指南，代码推送至 GitLab 即可；
3. 若页面出现提交/归档入口，点击并等待“最近一次归档时间”更新；
4. 若平台生成 `.tgz`，下载并确认其中包含代码、`docs/` 与 `README.md`；
5. 若平台提供归档入口，后续再次推送后需再次归档（页面会提示“项目库有更新”）。

> 若平台要求填写表单，仅填写**仓库地址**（浏览器地址栏中的 GitLab 项目 URL，不带尾部斜杠、不加空格）。
> 若平台校验失败，再尝试 Clone 中的 HTTPS 地址（带 `.git`）。

**镜像时点**：12/06、12/13、12/18、12/20、12/24（提交前最后一次）。
使用 `./tools/team/mirror.sh` 一次推送 `main` + `master`。

---

## 3. 必须提交的四类材料

| 类别 | 赛题原话（要点） | 本作品对应物 | 负责人 | 截止 |
|---|---|---|---|---|
| **工程文件** | 完整工程；源码（有注释，中英文均可）；辅助编译、辅助建立编译环境的文件 | 本仓库 + Docker 镜像 + `Makefile` + `docs/team/ONBOARDING.md` §2 + `docs/ptrace-design.md` §10 | P1 | 12/20 |
| **设计文档** | 思路过程、各模块设计、实现重点与创新点、功能与性能测试（含与类似项目对比） | `docs/ptrace-design.md`（含 §6 对比、§7 性能、§8 创新） | P1+P2 | 12/22 |
| **过程性资料** | 各阶段过程文档、开发历史、线上仓库提交记录 | `PROJECT_JOURNAL.md`、`docs/team/journal/*.md`、GitLab commit/PR 记录、`docs/competition/commit-history.txt` | P3 | 12/22 |
| **演示视频** | 视频，**README 里给出链接** | 约 5 分钟录屏（赛题未规定硬性时长）；`docs/competition/DEMO_SCRIPT.md` | P1 | 12/24 |

### 3.1 工程文件检查

- [ ] `make kernel` 能在干净的 Docker 容器中成功执行；
- [ ] `make run_kernel AUTO_TEST=regression` 输出 `All regression tests passed.`；
- [ ] 关键代码具有注释（尤其 `arch/x86/ptrace.rs`、`ptrace/mod.rs`、`syscall/ptrace.rs`）；
- [ ] 未提交 `target/`、`qemu.log`、`*.img`、`test/initramfs/build/`；
- [ ] `kernel/` 中没有新增 `unsafe`。

### 3.2 设计文档检查

- [ ] 背景与问题（Linux ptrace 语义、星绽缺口）；
- [ ] 现状表（已支持 / 缺失 request）；
- [ ] 总体设计（分层图、状态机、权限模型）；
- [ ] 关键实现（ATTACH/DETACH、GETREGSET、SYSCALL、安全门）；
- [ ] Rust/OSTD 安全论证（无 unsafe、TCB、VmIo）；
- [ ] 测试与一致性（回归、kselftest、差分、**与 Linux/gVisor 的对比**）；
- [ ] 性能（至少 3 个指标 + 方法）；
- [ ] 创新点（claim → mechanism → evidence）；
- [ ] 局限与未来工作；
- [ ] 复现步骤（Docker + make）。

### 3.3 过程性资料检查

- [ ] 三人的 journal 每周均有记录；
- [ ] GitLab 上可查看完整的 commit + PR 历史；
- [ ] 导出提交记录：

```bash
git log --since=2026-11-28 \
  --pretty=format:'%h %ad %an %s' --date=short \
  > docs/competition/commit-history.txt
```

- [ ] 每个里程碑在 `PROJECT_JOURNAL.md` 中标记完成。

### 3.4 演示视频检查

- [ ] 内部目标约 5 分钟；赛题未规定硬性时长，以演示清晰、完整为准；
- [ ] 有字幕或旁白；
- [ ] 演示 GDB attach → 断点 → 单步 → 寄存器 → 内存 → detach；
- [ ] 演示 strace（或自研 tracer）跟踪 `openat`；
- [ ] 演示一个安全负向（非祖先 attach 被 `EPERM`）；
- [ ] 视频链接写入 **README 顶部**（赛题明确要求）。

---

## 4. README 必须包含的内容

根目录 `README.md` 顶部已加入“比赛作品”区块，提交前请确认以下内容：

- [ ] 项目一句话简介；
- [ ] **演示视频链接**（12/24 前填写）；
- [ ] 设计文档链接；
- [ ] 使用/复现手册链接；
- [ ] 构建与运行命令（Docker + `make kernel` + `make run_kernel`）；
- [ ] 队伍信息（高校、队伍 ID、队伍名、选题）。

---

## 5. 提交前最终检查清单（12/24）

- [ ] GitLab `main` 和 `master` 均为最新代码，`git status` 干净；
- [ ] GitLab 项目名/描述符合 `asterinasptrace-hfut` 和“高校/队伍ID/队名/选题/项目名”；
- [ ] 项目可见性符合“公开代码和文档”的要求；
- [ ] README 视频链接可正常打开（无权限问题）；
- [ ] 视频能在**未登录**的浏览器中播放；
- [ ] 设计文档 PDF/网页版能正常打开（如果平台要求上传附件）；
- [ ] 若平台提供表单，其中填写的 GitLab 链接正确；
- [ ] 至少一人使用**新的浏览器/无痕窗口**打开提交链接并检查一次。

---

## 6. 演示视频脚本（内部目标约 5 分钟；时长非硬性要求，12/21 填写）

| 时间 | 内容 | 画面 |
|---|---|---|
| 0:00–0:30 | 问题：Linux 调试器依赖 ptrace，星绽缺 ATTACH/GETREGSET | 标题 + 现状表 |
| 0:30–1:00 | 本作品的工作内容（一句话）+ 架构图 | 分层图 |
| 1:00–2:30 | GDB attach → 断点 → 单步 → 寄存器 → detach | 终端录屏 |
| 2:30–3:30 | strace / 自研 tracer 跟踪 `openat`，并作为 `sctrace` 的输入 | 终端录屏 |
| 3:30–4:15 | 安全：非祖先 attach 被 `EPERM`；`kernel/` 无 unsafe | 终端 + 代码 |
| 4:15–5:00 | 数据：回归通过、kselftest、性能表；局限与未来工作 | 表格 |

> 录屏前先运行一次 `docs/competition/DEMO_SCRIPT.md`（12/21 撰写），
> 每一步均写明“命令 + 预期输出 + 失败时的兜底”。
