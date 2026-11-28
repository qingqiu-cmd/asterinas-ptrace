# 队友加入手册：从零到第一个 PR

> **⏰ 硬截止**：**12/20 全部构建完成，12/23 提交截止**。从 11/28 算只有 22 天，
> 范围与砍单见 [README.md](README.md) §6。**先绿，再秀。**
>
> 给新队友：**按顺序做**，每一步都写了“你应该看到什么”。
> 全部做完大约 40 分钟。卡住了先看 §7 的报错表，再问队长。
>
> 配套文件：[分工与计划](README.md) ｜ [接口契约](interfaces.md) ｜ [Git 详解](git-workflow.md) ｜ [命令速查](CHEATSHEET.md) ｜ [AI 提示词](AI_PROMPTS.md)

---

## 0. 一分钟了解这个项目

**我们在做什么**：给星绽（Asterinas）内核补一套 `ptrace`（调试器接口），
让 GDB、strace 这类工具能暂停、查看、修改另一个程序。
比赛评分：实现 50% + 文档 20% + Demo 20% + 创新 10%。

**三个人怎么分**（按代码的“层”分，不是按难易）：

| 角色 | 谁 | 一句话职责 | 主要文件 | 第一个任务 |
|---|---|---|---|---|
| **P1 内核主干** | `qingqiu-cmd`（队长） | 门卫 + 红绿灯：attach/detach、状态机 | `kernel/core/src/process/posix_thread/ptrace/`、`kernel/core/src/syscall/ptrace.rs` | P1-1 ATTACH 最小闭环 |
| **P2 寄存器翻译** | 待认领 | 把寄存器装进 Linux 规定的“带标签的盒子” | `kernel/core/src/arch/x86/ptrace.rs` | P2-1 `GETREGSET` + `NT_PRSTATUS` |
| **P3 工具与证据** | 待认领 | 测试、工具、Demo、文档（不碰内核） | `test/`、`tools/`、`docs/` | P3-1 guest 加 `strace` + 写 `attach_basic.c` |

**现在做到哪了**：

| 里程碑 | 状态 |
|---|---|
| M0 仓库 + 文档 + 钩子 | ✅ |
| 第一次 PR 练习 | ⬜（就是 §5） |
| P1-1 ATTACH | ⬜ |
| P2-1 GETREGSET | ⬜ |
| P3-1 guest strace | ⬜ |

**我们怎么协作**（一句话）：
**每个人在自己的分支上干活，通过 PR 合并进 `main`，合并前至少有一个人看过。**

---

## 1. PR 是什么？为什么不能直接 push `main`？

### 1.1 一个比喻

- `main` = 全组共用的**正式作业本**。
- 你的分支 = 你的**草稿纸**。
- PR（Pull Request）= 你把草稿纸递给大家：
  “我改了这几行，理由是……，你帮我看看，没问题就贴到正式作业本上。”
- Review = 组员检查。
- Merge = 贴上去。

如果你**直接往正式作业本上写**，写错了全组一起遭殃，而且没人知道是哪一笔写坏的。

### 1.2 PR 页面上的四块东西

| 区域 | 作用 |
|---|---|
| **Conversation** | 你写的“这个 PR 做了什么、怎么验证”，以及大家的评论 |
| **Commits** | 这个分支上有哪几条提交 |
| **Files changed** | **逐行 diff**：绿色是新增，红色是删除，可以点某一行留评论 |
| **Merge 按钮** | 检查没问题后，把改动合进 `main`（我们用 **Squash and merge**） |

### 1.3 为什么对我们三个小白特别重要

1. **防止互相覆盖**：每个人一个分支，不会你改一半我改一半。
2. **可追溯**：出问题时能查到“哪次提交、谁、为什么、验证了什么”。
3. **可回滚**：合并是一条提交，回滚只需 revert 一条。
4. **互相学习**：review 别人的 diff，比自己闷头写十行学得多。
5. **`main` 永远是能跑的**：这是后面跑回归、跑 Demo 的基础。

### 1.4 PR 不是什么

- 不是“代码必须完美才能提”。**小步 PR 更好**，一个 PR 只做一件事。
- 不是“形式主义”。描述里必须写**怎么验证的**（命令 + 输出）。
- 不是“只有大项目才用”。三个人、两个星期，越早用越省事。

### 1.5 一次 PR 的完整生命周期

```
① 从 main 开分支           git switch -c feat/xxx
        │
② 写代码、提交             git add / git commit
        │
③ 推分支                   git push -u origin feat/xxx
        │
④ 网页开 PR                Compare & pull request
        │
⑤ 队友 review              Approve / Request changes
        │
⑥ Squash and merge         改动进入 main
        │
⑦ 删分支 + 同步 main       git switch main && git pull --ff-only
```

---

## 2. 第一次加入：账号、权限、环境（15 分钟）

### 2.1 队长：把队友加进来

仓库页 → **Settings** → **Collaborators** → **Add people** → 输入队友 GitHub 用户名 → 权限选 **Write**。

> 注意：这是**仓库**的 Settings（`.../asterinas-ptrace/settings`），
> 不是账号的 Settings（`github.com/settings/...`）。

### 2.2 队友：接受邀请

去自己 GitHub 绑定的邮箱，点邀请邮件里的 **Accept invitation**。
没有邮件就去 <https://github.com/qingqiu-cmd/asterinas-ptrace> 点接受。

### 2.3 队友：配 SSH key（每人一次）

在**自己的终端**（不是 Docker 容器）里：

```bash
ssh-keygen -t ed25519 -C "你的GitHub邮箱"
# 连按 3 次回车（passphrase 先留空）

cat ~/.ssh/id_ed25519.pub
```

复制输出的**一整行**（`ssh-ed25519 AAAA... 邮箱`），然后：

1. 打开 **<https://github.com/settings/keys>**（账号设置，不是仓库设置）；
2. **New SSH key**；
3. Title 随便写，比如 `WSL2`；
4. Key type 选 **Authentication Key**；
5. 粘贴 → **Add SSH key**（可能要输密码 / 2FA）。

验证：

```bash
ssh -T git@github.com
```

**期望**：

```
Hi 你的用户名! You've successfully authenticated, but GitHub does not provide shell access.
```

> 常见坑：进错到仓库的 Settings，那里没有 SSH key；
> 或者 key 加到了另一个 GitHub 账号，会显示 `Hi 别人!`。

### 2.4 队友：clone 仓库

```bash
cd ~
git clone git@github.com:qingqiu-cmd/asterinas-ptrace.git
cd asterinas-ptrace
```

**期望**：看到 `kernel/`、`ostd/`、`test/`、`docs/` 等目录。

第一次 clone 如果问：

```
The authenticity of host 'github.com (...)' can't be established.
Are you sure you want to continue connecting (yes/no/[fingerprint])?
```

输入 `yes` 回车。

### 2.5 队友：设置身份 + 装钩子（重要）

```bash
git config user.name  "你的名字"
git config user.email "你的GitHub邮箱"
git config core.hooksPath .githooks
```

三条命令的作用：

| 命令 | 作用 |
|---|---|
| `user.name` / `user.email` | 让提交显示你的名字；邮箱要和 GitHub 账号一致 |
| `core.hooksPath .githooks` | 启用仓库里的 `pre-push` 钩子：**禁止直接 push `main`** |

验证：

```bash
git config --get core.hooksPath      # 应输出 .githooks
ls -l .githooks/pre-push             # 应有这个文件，且有 x 权限
```

> 钩子是**每个 clone 各自设置**的，不会自动同步；
> 换电脑、重新 clone 都要再执行一次。

### 2.6 验证清单（5 条，全过再往下）

```bash
cd ~/asterinas-ptrace
git status -sb                        # 期望：## main...origin/main，无改动
git log --oneline -3                  # 期望：看到 docs(team)... 等提交
git remote -v                         # 期望：origin 指向 qingqiu-cmd/asterinas-ptrace
git config --get core.hooksPath       # 期望：.githooks
ssh -T git@github.com                 # 期望：Hi 你的用户名!
```

嫌麻烦就一条命令：

```bash
./tools/team/preflight.sh
```

它会逐条检查上面几项，打 ✅ / ❌。**全 ✅ 再往下。**

---

## 3. 认识仓库：先读什么、谁管哪块

### 3.1 目录地图（只看我们相关的）

```
asterinas/
├── kernel/                 ← 内核（P1、P2 的战场）
│   └── core/src/
│       ├── arch/x86/ptrace.rs              ← P2：寄存器字节布局
│       ├── process/posix_thread/ptrace/    ← P1：状态机、stop/resume
│       └── syscall/ptrace.rs               ← P1：请求分发（P2 只加两行）
├── ostd/                   ← 唯一允许 unsafe 的框架层（尽量别碰）
├── test/initramfs/         ← 回归测试 + 虚拟机镜像（P3 的战场）
├── tools/                  ← 工具（P3 的战场）
├── docs/team/              ← 我们的分工、契约、日志
└── PROJECT_JOURNAL.md      ← 日志索引
```

### 3.2 先读这五份（按顺序）

| 顺序 | 文件 | 为什么读 |
|---|---|---|
| 1 | 本文件 | 你现在在读 |
| 2 | [README.md](README.md) | 三个人到底做什么、全局功能、六周节奏 |
| 3 | [interfaces.md](interfaces.md) | **接口契约**：谁的文件、两个接缝、字节格式 |
| 4 | [git-workflow.md](git-workflow.md) | Git 的完整版（本文件是精简版） |
| 5 | [AI_PROMPTS.md](AI_PROMPTS.md) | 卡住时怎么问 AI，才不会被“代写”带偏 |
| 6 | [P1_GUIDE.md](P1_GUIDE.md)（仅 P1） | 从“看懂”到“写出 ATTACH”的教材 + 沙盒练习 |

### 3.3 文件所有权（简化版）

| 谁 | 主要地盘 | 不要碰 |
|---|---|---|
| P1 | `ptrace/mod.rs`、`ptrace/util.rs`、`syscall/ptrace.rs` | `arch/x86/ptrace.rs`、`test/` |
| P2 | `arch/x86/ptrace.rs` | `ptrace/mod.rs` 的状态机 |
| P3 | `test/`、`tools/`、`docs/` | `kernel/` 下任何 `.rs` |

> 要改别人的文件：先开 issue，让主人改；紧急就两个人一起看。
> 详见 [interfaces.md](interfaces.md) §1。

### 3.4 每个角色的前置知识

| 角色 | 必须懂 | 先读什么 | 可以先不学 |
|---|---|---|---|
| **P1** | 进程/线程、信号、阻塞与唤醒、锁 | `man 2 ptrace` 的 ATTACH/DETACH；Linux `kernel/ptrace.c` 的 `ptrace_attach/detach`；现有 `ptrace/mod.rs` 的 stop/resume | x86 寄存器的字节布局 |
| **P2** | C 的 struct 内存布局、x86-64 通用寄存器、`iovec` | `/usr/include/x86_64-linux-gnu/sys/user.h`；`elf.h` 的 `NT_*`；XSAVE 前 512 字节 | 进程调度、信号状态机 |
| **P3** | C 基础（fork/exec/wait）、`make`、看日志 | `man 2 ptrace`、`man 2 wait`；现有 `debugger.c`；`tools/sctrace/README.md` | 内核锁、Rust 所有权 |

**三个人共同必读**：

1. `man 2 ptrace`（至少 ATTACH / DETACH / GETREGSET / SYSCALL 四节）；
2. [README.md](README.md) §1 的“老师与学生”比喻；
3. [interfaces.md](interfaces.md) §2 的两个接缝。

---

## 4. 每天的命令流（背下来）

### 4.1 开始一天

```bash
cd ~/asterinas-ptrace
git switch main
git pull --ff-only
git status -sb
```

**期望**：`## main...origin/main`，没有未提交的改动。
如果有改动，先处理（提交或 `git restore`），不要带着脏工作区切分支。

### 4.2 开一条分支

```bash
git switch -c feat/p2-getregset
```

或者用脚本（会先切到最新 `main`，再开分支）：

```bash
./tools/team/start-task.sh feat p2-getregset
```

> 脚本要求工作区干净；有未提交改动会拒绝，先提交或 `git restore`。

分支命名：

| 前缀 | 用途 | 例子 |
|---|---|---|
| `feat/` | 新功能 | `feat/p2-getregset` |
| `fix/` | 修 bug | `fix/p1-attach-race` |
| `test/` | 只加测试 | `test/p3-attach-basic` |
| `docs/` | 只改文档 | `docs/team-onboarding` |

> 分支名里带上角色（p1/p2/p3），一眼就知道是谁的。

### 4.3 写代码时随时看

```bash
git status            # 哪些文件改了
git diff              # 具体改了什么
git diff --stat       # 只统计行数
```

### 4.4 提交

```bash
git add 你改的文件        # 不要习惯性 git add .
git commit -m "feat(ptrace): find tracee by tid for ATTACH"
```

提交信息格式：`类型(范围): 一句话`

| 类型 | 用途 |
|---|---|
| `feat` | 新功能 |
| `fix` | 修 bug |
| `test` | 只加测试 |
| `docs` | 只改文档 |
| `chore` | 杂事（钩子、配置） |

### 4.5 推分支

```bash
git push -u origin feat/p2-getregset
```

**期望**：

```
 * [new branch]      feat/p2-getregset -> feat/p2-getregset
branch 'feat/p2-getregset' set up to track 'origin/feat/p2-getregset'.
```

> 如果被钩子拦住，说明你在往 `main` 推——检查你在哪条分支：`git branch --show-current`。

### 4.6 在网页开 PR

1. 打开 <https://github.com/qingqiu-cmd/asterinas-ptrace>；
2. 顶部会出现黄色条 **Compare & pull request**，点它；
3. 标题 = 你的 commit 信息；
4. 正文按模板填：**做了什么 / 对应任务 / 怎么验证的 / 影响谁**；
5. 右边 **Reviewers** 选一个人（轮转：P1→P2→P3→P1）；
6. **Create pull request**。

### 4.7 当 reviewer

只看三件事：

1. **能编译吗？测试贴了吗？**（没有输出的“应该可以”直接打回）
2. **有没有偷偷改别人的文件或接口？**
3. **有没有 `unsafe`、构建产物、密钥？**

三种操作：

| 按钮 | 什么时候用 |
|---|---|
| **Approve** | 没问题，可以合 |
| **Request changes** | 有问题，必须改 |
| **Comment** | 只是提问/建议，不挡合并 |

> 不要直接帮对方改代码，让对方自己改——这样他才会。

### 4.8 合并（作者或 reviewer 都可以）

- 点 **Squash and merge**（把分支上的多条小提交压成一条，`main` 历史干净）；
- 确认 → **Delete branch**。

### 4.9 收尾 + 同步

```bash
git switch main
git pull --ff-only
git branch -d feat/p2-getregset
```

### 4.10 如果 `main` 更新了，我的分支落后了

```bash
git switch main
git pull --ff-only
git switch feat/p2-getregset
git merge main
# 有冲突就解决（见 §6），没有就
git push
```

---

## 5. 第一次 PR 练习（30 分钟）

### 5.1 练什么

把团队基础设施——`pre-push` 钩子（禁止直推 `main`）和给队友看的文档——
通过一次完整的 **分支 → 提交 → 推送 → PR → 合并 → 收尾** 合进 `main`。

### 5.2 为什么选这个改动

- **很小**：一个 shell 钩子 + 几份文档，不会影响内核；
- **有真实作用**：以后谁直推 `main` 会被拦；
- **容易验证**：推 `main` 被拦、推分支放行；
- **是团队基础设施**：队友 clone 后就能用，也能马上读到这份手册。

### 5.3 命令（在 `~/asterinas` 里）

```bash
cd ~/asterinas

# 0) 确认在 main 且干净
git switch main
git status -sb

# 1) 开分支
git switch -c chore/onboarding-and-hook

# 2) 提交（钩子 + docs/team 整个文件夹）
git add .githooks/pre-push docs/team
git commit -m "chore(team): add onboarding guide and pre-push hook"

# 3) 推分支
git push -u origin chore/onboarding-and-hook
```

### 5.4 网页操作

1. 仓库页 → **Compare & pull request**；
2. 标题：`chore(team): add onboarding guide and pre-push hook`；
3. 正文按模板填，验证写下面两条命令的真实输出：

   ```bash
   printf 'refs/heads/main 1111111111111111111111111111111111111111 refs/heads/main 2222222222222222222222222222222222222222\n' | .githooks/pre-push origin; echo "exit=$?"
   # 期望：打印“不允许直接 push 到 main”，exit=1

   printf 'refs/heads/feat/x 1111111111111111111111111111111111111111 refs/heads/feat/x 2222222222222222222222222222222222222222\n' | .githooks/pre-push origin; echo "exit=$?"
   # 期望：无输出，exit=0
   ```
4. **Create pull request**；
5. **Squash and merge** → **Confirm merge** → **Delete branch**。

### 5.5 收尾

```bash
git switch main
git pull --ff-only
git branch -d chore/onboarding-and-hook
git log --oneline -3
```

**期望**：最新一条是 `chore(team): add onboarding guide and pre-push hook`。

### 5.6 这个练习的真正目的（5 条）

1. 把整套动作走一遍，形成肌肉记忆——以后写内核代码时不用再想“下一步是什么”。
2. 验证钩子真的能拦住直推 `main`。
3. 留下一个**范例 PR**，以后大家照着写描述和验证。
4. 提前暴露环境问题（SSH、权限、换行符、钩子没装），而不是等到第三周。
5. 练习“看 diff + 写验证”——这是后面互相 review 内核代码的基础。

---

## 6. 冲突怎么办

冲突 = 两个人改了**同一行**。Git 会在文件里画：

```
<<<<<<< HEAD
你的版本
=======
对方的版本
>>>>>>> main
```

处理：

```bash
git switch main
git pull --ff-only

git switch feat/你的分支
git merge main          # 这里会告诉你哪些文件冲突

# 用编辑器打开冲突文件，保留正确内容，删掉 <<<<<<< ======= >>>>>>> 三行
git add 冲突的文件
git commit
git push
```

规则：

- **谁的分支谁解决**，不要让队友代劳；
- 解不了就把 `git status` + 冲突文件贴到群里，两个人一起看；
- 预防：一个文件一个主人、PR 小、每天先 `git pull --ff-only`。

---

## 7. 常见报错对照表

| 报错 / 现象 | 原因 | 解决 |
|---|---|---|
| `Permission denied (publickey)` | SSH key 没配好 / 加错账号 | 重做 §2.3；`ssh -T git@github.com` 看 `Hi 谁` |
| `Repository not found` | 仓库名错 / 没接受邀请 / 不是这个账号 | 确认邀请已接受、URL 是 `qingqiu-cmd/asterinas-ptrace` |
| `git@github.com:<xxx>: No such file or directory` | 把文档里的 `<占位符>` 原样复制了 | 删掉尖括号，换成真实内容 |
| `remote origin already exists` | 重复 `git remote add` | 用 `git remote -v` 看，已有就别再加 |
| `Updates were rejected`（non-fast-forward） | 远端有你没有的提交 | `git pull --ff-only` 后再 push；不要 `--force` |
| `❌ 不允许直接 push 到 main` | 钩子生效了，你在 main 上 | `git switch -c feat/xxx` 再推 |
| `src refspec main does not match any` | 还没有提交 | 先 `git commit` |
| `nothing to commit, working tree clean` | 没有未提交改动 | 正常；用 `git log` 看已提交的 |
| `git status` 看不到刚改的文件 | 文件在仓库外（如 `/tmp`） | 确认 `pwd` 在 `~/asterinas-ptrace` |
| 文件改不动 / `Permission denied` | Docker 里 `make` 生成的文件属主是 root | 宿主机执行 `sudo chown -R $USER:$USER ~/asterinas` |
| `detected dubious ownership` | 仓库属主和当前用户不一致 | 按提示执行 `git config --global --add safe.directory <路径>` |
| 换行符全变了 | WSL/Windows 的 CRLF | `git config --global core.autocrlf false`，再重新 checkout |
| 提交作者是 root | 在容器里 commit 了 | 以后只在宿主机 commit；已发生的用 `git commit --amend --author=...` |
| 提交没显示头像 | 邮箱没验证 / 和账号不一致 | GitHub → Settings → Emails 验证 |
| `ssh: connect to host github.com port 22: Connection timed out` | 22 端口被封 | 走 HTTPS + Token，或换网络 |
| `Could not resolve hostname` | DNS/网络 | 换网络；WSL 里试 `ping github.com` |
| `fatal: not a git repository` | 不在仓库目录 | `cd ~/asterinas-ptrace` |
| 想撤销未提交的修改 | — | `git restore 文件名` |
| 想撤销刚 commit 未 push 的 | — | `git reset --soft HEAD~1`（保留改动） |
| 已经 push 了想撤销 | — | **不要 reset**，再提交一个修复 commit |

---

## 8. 红线（碰到就是事故）

- 不在 `kernel/` 里写 `unsafe`；
- 不绕过 `check_alien_access_from`（权限门）；
- 为了“通过”而改测试脚本、删 `blocklists`（要移除必须附 kselftest 证据）；
- 不直接 push `main`；
- 不提交 `target/`、`qemu.log`、`*.img`、`test/initramfs/build/`；
- 不在仓库里放密钥、token、密码；
- 不写“应该可以”“大概能过”——要么贴命令和输出，要么写“未验证”。

---

## 9. 求助顺序

1. 先在 §7 报错表里找；
2. 再看 [git-workflow.md](git-workflow.md) 的对应章节；
3. 问队友时，**一次给全**：
   - 你执行了什么命令（原样复制）；
   - 完整报错（不要只截最后一行）；
   - `git status -sb` 的输出；
   - 你想做什么。
4. 最后才问 AI / 老师。

---

## 10. 队长发送清单（照着做）

### 10.1 发之前先确认

- [ ] 两位队友的 GitHub 用户名已经加进 **Settings → Collaborators**（权限 **Write**）
- [ ] `main` 上已经有 `docs/team/ONBOARDING.md`、`CHEATSHEET.md`、`AI_PROMPTS.md`
- [ ] 你本地跑 `./tools/team/preflight.sh` 全 ✅

### 10.2 发什么、按什么顺序

| 顺序 | 发什么 | 为什么 |
|---|---|---|
| 1 | 仓库链接 | 先让她们能打开 |
| 2 | “先读 ONBOARDING §2” | 加入流程 |
| 3 | “跑 `./tools/team/preflight.sh`，把输出发我” | 你远程判断环境对不对 |
| 4 | 分工 + 第一个任务 + 前置知识 | 加入后立刻知道干什么 |

**不用发文件**：仓库是私有的，她们接受邀请后 clone 就能看到全部文档。
如果 SSH 还没配好，让她们先看 §2.3。

### 10.3 三段可直接粘贴的消息

**消息 1（加入）**

```
仓库：https://github.com/qingqiu-cmd/asterinas-ptrace （私有）

我已经把你加进 Collaborators 了，去邮箱点 Accept invitation。
然后按 docs/team/ONBOARDING.md 的 §2 做：
1. 配 SSH key（§2.3）
2. clone（§2.4）
3. git config core.hooksPath .githooks（§2.5）

卡住就把完整报错贴群里，不要只发“不行”。
```

**消息 2（自检）**

```
在仓库根目录跑：
./tools/team/preflight.sh

把输出整段发我。全 ✅ 就可以往下走。
```

**消息 3（分工 + 任务）**

```
P2（寄存器翻译）：
- 先读 ONBOARDING §3 + interfaces.md 的 §2/§3
- 前置知识：C 的 struct 布局、x86-64 通用寄存器、iovec
- 第一个任务 P2-1：GETREGSET + NT_PRSTATUS
- 用 docs/team/AI_PROMPTS.md 的 §2 当 AI 提示词

P3（工具与证据）：
- 先读 ONBOARDING §3 + README 的 §4
- 前置知识：C 基本语法、Linux 上 ptrace/wait 的用法、make 是什么
- 第一个任务 P3-1：guest 加 strace + 写 attach_basic.c
- 用 docs/team/AI_PROMPTS.md 的 §3 当 AI 提示词
```

### 10.4 时间安排（按 12/20 倒排）

- **11/28（今天）**：发消息 1 + 2，等她们自检通过；
- **11/29**：发消息 3，认领 P2 / P3；
- **11/30**：各自开第一条任务分支（`./tools/team/start-task.sh ...`），
  晚上 21:00 第一次站会；
- **12/02**：M1 ATTACH 停住；**12/04**：M2 DETACH + M3 GETREGSET；
- **12/18**：代码冻结；**12/20**：构建完成；**12/23**：提交完成。
