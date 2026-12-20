# 比赛提交清单

> **硬截止：12/20 全部构建完成；12/24 全部提交完成（内部目标 12/23）。**
>
> 12/15 晚更新：最终截止 12/24，内部目标 12/23；代码冻结安排见 `docs/team/HANDOFF.md` §10/§14。
> 官方平台：<https://os.educg.net>
> 本文件按赛题截图整理；平台若有更新，以平台通知为准。

---

## 1. 关键日期

| 日期 | 要发生什么 | 谁盯 |
|---|---|---|
| 11/30 | M0 基线绿（`make kernel` + 回归） | P1 |
| 12/02 | M1 ATTACH 停住 | P1 |
| 12/04 | M2 DETACH + M3 GETREGSET | P1 + P2 |
| 12/10 | M4 GDB 全链路 | P1 + P2 + P3 |
| 12/11 | M5 strace `-p` 全链路 | P1 + P2 + P3 |
| 12/17 | M6 kselftest（或记录部分通过原因） | P1 |
| **12/18** | **功能冻结**：不再加新功能；12/19 内核冻结；12/20 全部代码冻结 | 全体 |
| **12/20** | **全部构建完成**：全量回归 + demo 彩排 | 全体 |
| **12/21–12/24** | 录屏、README、GitLab 镜像、平台提交 | P3 主责 |

---

## 2. 提交到哪里（重要）

赛题要求：**在 GitLab 项目内开发，并通过 GitLab 项目链接提交评测**。
最终代码必须在**平台自动创建的 GitLab 仓库**里，不是我们的 GitHub 仓库。

### 2.0 两个平台怎么分工（别每天两边都推）

| 平台 | 角色 | 用来干什么 | 谁操作 |
|---|---|---|---|
| **GitHub** `qingqiu-cmd/asterinas-ptrace` | 日常开发仓库 | 开分支、PR、review、跑测试、写日志 | 三个人每天 |
| **比赛 GitLab** `.../asterinasptrace-hfut` | **官方提交仓库** | 归档、评测、评委看 | 队长在里程碑镜像 |
| **比赛平台** `os.educg.net` | 提交入口 | 点“提交GitLab仓库”归档、填仓库地址 | 队长 12/24 |

- 两个平台**不互通**，没有自动同步；`git push` 是唯一的桥。
- 同一份 commit 推到两边，**hash 一样、作者一样、历史一样**。
- **不要**在 GitLab 上日常开分支/PR，否则两边历史分叉，合并很痛。
- 镜像用 `./tools/team/mirror.sh`（推 `main → master` + `main`）。
- 不要等到最后才推：至少 12/13、12/18、12/20、12/24 各推一次。
  （最后一次性 `git push` 也会带完整历史，但风险集中，忘记点归档就前功尽弃。）

> **平台页面实测（11/28）**
>
> - 平台项目 `project3331747`（Project ID `47845`），**0 Commit / 0 Branch / 1 Member**；
> - **推拉代码只支持 HTTPS，不支持 SSH**；
> - 平台按 **`master` 分支**归档（“将 GitLab 项目 master 分支归档至教学平台”）；
> - 开发完成后要手动点黄色 **“提交GitLab仓库”**，平台生成 `.tgz` 快照；
> - 提交时只填仓库地址，**不要加多余字符**。

### 2.1 进入 GitLab（队长，5 分钟）

1. 在比赛页面点项目名 `project3331747`；
2. 跳到 GitLab 登录页：**账号 = 队伍 ID / 平台账号**，**密码 = 右上角“修改密码”后设置的新密码**；
3. 登录后看到空仓库（0 commits）。

> 账号长这样：`T2026193599912773`（比赛平台“个人信息”里的**用户名**，
> 也是 `T2026193599912773@eduxiji.net` 的前缀）。
>
> **队长用队伍 ID 注册 GitLab 是可以的**：项目 URL 的 namespace 就是队伍 ID，
> 说明你就是这个项目的 Owner。**不要再注册第二个账号**。
> 但**队友必须用个人账号**（course.educg.net → GitLab），不要三个人共用队伍 ID，
> 否则提交记录分不清是谁。
> 如果登录框明确要邮箱，就填 `T2026193599912773@eduxiji.net`。
> **不是**队名 `CAS大法好队`，也**不是** GitHub 账号。
>
> 登录失败：先回比赛平台右上角 **“修改密码”** 重置一次，再用新密码登 GitLab。

### 2.2 先改名，再拿 URL（顺序很重要）

1. GitLab 左侧 **Settings → General → Project name** 改成 `XX-Y`；
2. **Project description** 填：`高校名称，队伍ID，队伍名，选题方向，项目名称`；
3. **Visibility**：赛题要求公开代码和文档；如果当前是 Private，
   按平台要求改为 **Public**（不确定就先问组委会，不要自己乱改）；
4. 保存后，点右上角蓝色 **Clone** → **Clone with HTTPS**，复制 URL；
5. 填到下面的表里。

> 注意 GitLab 有两个东西：
> - **Project name**（Settings → General）：页面标题显示的名字，改成 `XX-Y` 就是它；
> - **Project path / slug**（Settings → General → Advanced → Change path）：URL 里的
>   `project3331747-420670`。
>
> 比赛要求的是**项目名称**，不是 URL。所以：
> **只改 Project name，不要改 path**——改了 path 反而要重新配 remote。
> 如果你只改了 name 发现 URL 没变，那是**正常的**，不是没生效。
>
> 另外：**比赛平台页面**上的 `project3331747` 是平台内部项目名，
> **不会**随 GitLab 改名而变；以 GitLab 页面左上角标题为准。
>
> **判断改名成功的标准**：项目主页 H1 变成 `XX-Y`，并出现绿色
> “Project was successfully updated”。如果 H1 没变：
> 1) 确认你点的是页面底部的 **Save changes**（不是 Web IDE 的 Commit changes）；
> 2) 确认你的角色是 Maintainer/Owner（**Manage → Members** 里看）；
> 3) 名字用 ASCII（如 `ptrace-asterinas`），避开特殊字符。

| 项 | 值 |
|---|---|
| GitLab URL（HTTPS） | 以 **Code → Clone with HTTPS** 为准（改名后 URL 可能变） |
| Clone URL（带 `.git`） | 同上，复制时确认结尾是 `.git` |
| 项目 ID | `47845` |
| 平台项目名 | `project3331747-420670` → 显示名改为 `XX-Y`（**URL 不变**） |
| 队伍 ID / GitLab 账号 | `T2026193599912773` |
| 队伍名 | `CAS大法好队` |
| 高校名称 | `TODO` |
| 选题方向 | `TODO` |

### 2.3 把队友加进 GitLab（不是 GitHub）

平台项目只有 **1 Member**，说明队友还没进来。

1. 队友先注册：<https://course.educg.net/sv2/indexexp/contest/index.jsp>；
2. 顶部导航点 **GitLab**，平台会自动创建 GitLab 账号；

> **不要**让队友直接去 `gitlab.eduxiji.net` 点注册——
> 比赛 GitLab 的**公开注册是关闭的**，会提示“注册功能已经关闭”。
> 正确入口是**比赛平台**：先在平台登录，再从平台点进 GitLab，
> 平台会自动给她们建号。
>
> **在 GitLab 里搜不到队友？** 先确认她能在 `https://gitlab.eduxiji.net`
> 用那个用户名**登录**。如果只能登录 `course.educg.net`，说明她只有课程平台账号，
> **还没建 GitLab 账号**——让她登录课程平台后点一次顶部 **GitLab**。
> 建好后，让她打开右上角头像 → **View profile**，把地址栏里的
> `https://gitlab.eduxiji.net/<用户名>` 发你，用那个精确用户名邀请。
3. 队长在 GitLab 项目 → **Manage → Members → Invite members**；
   - 用户名输入框**支持多选**：输入两个队友的用户名/邮箱，逐个选中，**一次 Invite**；
   - 角色选 **Developer**（能看代码、能推送；只想让她们看就选 Reporter）；
4. 确认 Members 变成 3。

> **不能**一键邀请“整个比赛队伍”：比赛平台的队伍名单和 GitLab 成员是两套，
> 平台不会自动同步。最省事的就是在同一个弹窗里多选两个人。
> 也不建议为了这个去建 GitLab Group / 迁移项目——时间不够，还会改 URL。

> GitHub 的 Collaborators 和 GitLab 的 Members 是**两套**，互不相通。

### 2.4 本地加远端并推（HTTPS）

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
- 想少输几次：`git config --global credential.helper store`
  （明文存 `~/.git-credentials`，比赛机器可接受；**不要提交这个文件**）；
- 本地 `pre-push` 钩子**只拦 GitHub（`origin`）的 `main`**；
  推 GitLab 的 `main` / `master` 放行（2026-11-28 已调整）；
- 平台按 **`master`** 归档，所以 **`master` 必须存在且最新**；
- 在 GitLab **Settings → Repository → Default branch** 把默认分支设为 `master`
  （或至少保证每次镜像都推 `main:master`）。

**常见报错**：

| 报错 | 原因 | 解决 |
|---|---|---|
| `Authentication failed` | 账号/密码错 | 用队伍 ID + 重置密码；开了 2FA 就用 PAT 当密码 |
| `Repository not found` | URL 错 / 没权限 | 重新 Clone；确认是项目 Member |
| `non-fast-forward` | 平台仓库有初始提交 | **仅首次**可 `git push gitlab main:master --force` |
| `You are not allowed to push` | 角色不够 | 让队长设成 Developer / Maintainer |

### 2.4.1 推送被拒：`LFS objects are missing`

现象：

```
remote: GitLab: LFS objects are missing. Ensure LFS is properly set up ...
! [remote rejected]     main -> master (pre-receive hook declined)
```

原因：Asterinas 的**旧历史**里有 Git LFS 指针，本地没有 LFS 对象；
当前代码（HEAD）里没有 LFS 文件。认证和上传都成功了，是服务器的 LFS 检查拒收。

**办法 A：关掉项目的 Git LFS（保留完整历史，先试这个）**

GitLab → **Settings → General → Visibility, project features, permissions**
→ 找到 **Git LFS** → 关掉 → **Save changes** → 重新 push。

> 当前代码没有 LFS 文件，关掉不影响；历史里的旧图片会变成指针文本，但没人看。

**办法 B：推一个“干净快照”（不含上游历史，确定能过）**

```bash
./tools/team/gitlab-snapshot.sh "snapshot: $(date +%F)"
```

- 只含当前文件，不含旧 LFS 指针；
- 不切换分支、不改工作树；
- 历史是线性的里程碑快照；之后每次里程碑都跑一次；
- 注意：用快照后，`mirror.sh` 不再适用（两边历史无关），统一用这个脚本。

> **不要**用 `git switch --orphan`——它会清空工作区（实测）。
> 脚本用的是 `git commit-tree`，安全。

**办法 C（不推荐）：安装 git-lfs 拉全部历史**

可能需要几百 MB，且旧对象可能已从上游删除；22 天里不值得赌。

### 2.5 归档（真正的“提交”动作，12/24 做）

1. 最后一次 `git push gitlab main:master`；
2. 回比赛页面，点黄色 **“提交GitLab仓库”**；
3. 等右侧“最近一次归档时间”更新；
4. 下载 `.tgz`，解压确认有代码 + `docs/` + `README.md`；
5. 如果之后又 push 了，**必须再点一次**（页面会提示“项目库有更新”）。

> 提交表单里只填**仓库地址**（浏览器地址栏的 GitLab 项目 URL，不带尾部斜杠、不加空格）。
> 如果平台校验失败，再试 Clone 里的 HTTPS 地址（带 `.git`）。

**镜像时点**：12/06、12/13、12/18、12/20、12/24（提交前最后一次）。
用 `./tools/team/mirror.sh` 一次推 `main` + `master`。

---

## 3. 必须提交的四类材料

| 类别 | 赛题原话（要点） | 我们的对应物 | 负责人 | 截止 |
|---|---|---|---|---|
| **工程文件** | 完整工程；源码（有注释，中英文均可）；辅助编译、辅助建立编译环境的文件 | 本仓库 + Docker 镜像 + `Makefile` + `docs/team/ONBOARDING.md` §2 + `docs/ptrace-design.md` §10 | P1 | 12/20 |
| **设计文档** | 思路过程、各模块设计、实现重点与创新点、功能与性能测试（含与类似项目对比） | `docs/ptrace-design.md`（含 §6 对比、§7 性能、§8 创新） | P1+P2 | 12/22 |
| **过程性资料** | 各阶段过程文档、开发历史、线上仓库提交记录 | `PROJECT_JOURNAL.md`、`docs/team/journal/*.md`、GitLab commit/PR 记录、`docs/competition/commit-history.txt` | P3 | 12/22 |
| **演示视频** | 视频，**README 里给出链接** | 约 5 分钟录屏（赛题未规定硬性时长）；`docs/competition/DEMO_SCRIPT.md` | P3 | 12/24 |

### 3.1 工程文件检查

- [ ] `make kernel` 能在干净的 Docker 容器里成功；
- [ ] `make run_kernel AUTO_TEST=regression` 输出 `All regression tests passed.`；
- [ ] 关键代码有注释（尤其 `arch/x86/ptrace.rs`、`ptrace/mod.rs`、`syscall/ptrace.rs`）；
- [ ] 没有提交 `target/`、`qemu.log`、`*.img`、`test/initramfs/build/`；
- [ ] `kernel/` 里没有新增 `unsafe`。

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

- [ ] 三个人的 journal 每周都有记录；
- [ ] GitLab 上能看到完整的 commit + PR 历史；
- [ ] 导出提交记录：

```bash
git log --since=2026-11-28 \
  --pretty=format:'%h %ad %an %s' --date=short \
  > docs/competition/commit-history.txt
```

- [ ] 每个里程碑在 `PROJECT_JOURNAL.md` 里打勾。

### 3.4 演示视频检查

- [ ] 内部目标约 5 分钟；赛题未规定硬性时长，以演示清晰、完整为准；
- [ ] 有字幕或旁白；
- [ ] 演示 GDB attach → 断点 → 单步 → 寄存器 → 内存 → detach；
- [ ] 演示 strace（或我们的 tracer）跟踪 `openat`；
- [ ] 演示一个安全负向（非祖先 attach 被 `EPERM`）；
- [ ] 视频链接写进 **README 顶部**（赛题明确要求）。

---

## 4. README 必须包含的内容

根目录 `README.md` 顶部已加“比赛作品”区块，提交前确认：

- [ ] 项目一句话；
- [ ] **演示视频链接**（12/24 前填）；
- [ ] 设计文档链接；
- [ ] 使用/复现手册链接；
- [ ] 构建与运行命令（Docker + `make kernel` + `make run_kernel`）；
- [ ] 队伍信息（高校、队伍 ID、队伍名、选题）。

---

## 5. 提交前最终 checklist（12/24）

- [ ] GitLab `main` 是最新代码，`git status` 干净；
- [ ] GitLab 项目名/描述符合 `XX-Y` 和“高校/队伍ID/队名/选题/项目名”；
- [ ] 项目可见性符合“公开代码和文档”的要求；
- [ ] README 视频链接可点开（无权限问题）；
- [ ] 视频能在**无登录**的浏览器里播放；
- [ ] 设计文档 PDF/网页版能打开（如果平台要求上传附件）；
- [ ] 平台表单里填的 GitLab 链接正确；
- [ ] 至少一个人用**新的浏览器/无痕窗口**把提交链接点一遍。

---

## 6. Demo 视频脚本（内部目标约 5 分钟；时长非硬性要求，12/21 填）

| 时间 | 内容 | 画面 |
|---|---|---|
| 0:00–0:30 | 问题：Linux 调试器依赖 ptrace，星绽缺 ATTACH/GETREGSET | 标题 + 现状表 |
| 0:30–1:00 | 我们做了什么（一句话）+ 架构图 | 分层图 |
| 1:00–2:30 | GDB attach → 断点 → 单步 → 寄存器 → detach | 终端录屏 |
| 2:30–3:30 | strace / 我们的 tracer 跟踪 `openat`，喂给 `sctrace` | 终端录屏 |
| 3:30–4:15 | 安全：非祖先 attach 被 `EPERM`；`kernel/` 无 unsafe | 终端 + 代码 |
| 4:15–5:00 | 数据：回归通过、kselftest、性能表；局限与未来工作 | 表格 |

> 录屏前先跑一遍 `docs/competition/DEMO_SCRIPT.md`（12/21 写），
> 每一步都写“命令 + 预期输出 + 失败时的兜底”。
