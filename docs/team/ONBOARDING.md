# 队友加入手册：从零到第一个 PR

> **截止时间**：**12/20 全部构建完成，12/24 提交截止（内部目标 12/23）**。自 11/28 起至 12/24 提交，时间安排较为紧张。
> 范围与裁剪方案见 [README.md](README.md) §6。**先确保测试通过，再展示功能。**
>
> 新队友应**按顺序执行**，每一步均注明预期结果。
> 全部完成约需 40 分钟。遇到问题应先查阅 §7 的报错表，再向队长咨询。
>
> 配套文件：[分工与计划](README.md) ｜ [接口契约](interfaces.md) ｜ [Git 详解](git-workflow.md) ｜ [命令速查](CHEATSHEET.md) ｜ [AI 提示词](AI_PROMPTS.md)

---

## 0. 一分钟项目概述

**项目目标**：为星绽（Asterinas）内核实现一套 `ptrace`（调试器接口），使 GDB、strace 等工具能够暂停、查看并修改另一个程序。
比赛评分：实现 50% + 文档 20% + Demo 20% + 创新 10%。

**三人分工**（按代码分层划分，而非按难度划分）：

| 角色 | 负责人 | 主要职责 | 主要文件 | 第一个任务 |
|---|---|---|---|---|
| **P1 内核主干** | `qingqiu-cmd`（队长） | 权限判定与状态控制：attach/detach、状态机 | `kernel/core/src/process/posix_thread/ptrace/`、`kernel/core/src/syscall/ptrace.rs` | P1-1 ATTACH 最小闭环 |
| **P2 寄存器翻译** | `sevenppp7` | 按 Linux 规定的标签格式组织寄存器数据 | `kernel/core/src/arch/x86/ptrace.rs` | P2-1 `GETREGSET` + `NT_PRSTATUS` |
| **P3 工具与证据** | `qzcy634` | 测试、工具、Demo、文档（不涉及内核） | `test/`、`tools/`、`docs/` | P3-1 guest 加 `strace` + 写 `attach_basic.c` |

**当前进度**：

| 里程碑 | 状态 |
|---|---|
| M0 仓库 + 文档 + 钩子 | 已完成 |
| 第一次 PR 练习 | 已完成 |
| P1-1 ATTACH | 已完成 |
| P2-1 GETREGSET | 已完成 |
| P3-1 guest strace | 已完成 |

**协作方式**：
**各成员在各自分支上开发，通过 PR 合并进 `main`，合并前至少经一人审阅。**

---

## 1. PR 的作用与禁止直接 push `main` 的原因

### 1.1 分支、PR 与合并的基本关系

- `main`：全组共用的**正式分支**。
- 成员分支：个人的**开发空间**。
- PR（Pull Request）：成员向全组提交审阅请求，说明改动的行、理由与验证结果，经确认后合入 `main`。
- Review：组员对变更进行检查。
- Merge：将变更合入 `main`。

若直接向 `main` 写入，错误会影响全组，且无法确定问题由哪次修改引入。

### 1.2 PR 页面的四个区域

| 区域 | 作用 |
|---|---|
| **Conversation** | 成员填写的“该 PR 做了什么、如何验证”以及评论文本 |
| **Commits** | 该分支包含的提交记录 |
| **Files changed** | **逐行 diff**：绿色为新增，红色为删除，可点击某一行发表评论 |
| **Merge 按钮** | 检查通过后，将变更合入 `main`（本项目使用 **Squash and merge**） |

### 1.3 对三人初始协作的重要性

1. **避免相互覆盖**：成员各自使用分支，不会出现两人同时修改同一部分的情况。
2. **可追溯**：问题出现时，可查询“哪次提交、由哪位成员完成、原因与验证内容”。
3. **可回滚**：合并生成一条提交，回滚时只需 revert 一条。
4. **相互学习**：审阅他人的 diff，比独立编写若干行代码的学习效果更好。
5. **`main` 始终可运行**：这是后续执行回归测试与 Demo 的基础。

### 1.4 关于 PR 的常见误解

- PR 并不要求代码达到完美状态。**小步 PR 更为适宜**，每个 PR 只处理一项工作。
- PR 不属于形式化流程。描述中必须写明**验证方式**（命令 + 输出）。
- PR 并非仅适用于大型项目。三个人、两个星期的协作中，越早采用越能减少问题。

### 1.5 单次 PR 的完整生命周期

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

## 2. 首次加入：账号、权限与环境（15 分钟）

### 2.1 队长：添加队友

仓库页 → **Settings** → **Collaborators** → **Add people** → 输入队友 GitHub 用户名 → 权限选 **Write**。

> 注意：此处为**仓库**的 Settings（`.../asterinas-ptrace/settings`），
> 而非账号的 Settings（`github.com/settings/...`）。

### 2.2 队友：接受邀请

在绑定 GitHub 账号的邮箱中打开邀请邮件，选择 **Accept invitation**。
若未收到邮件，可访问 <https://github.com/qingqiu-cmd/asterinas-ptrace> 并接受邀请。

### 2.3 队友：配置 SSH key（每人一次）

在**宿主机终端**（非 Docker 容器）中执行：

```bash
ssh-keygen -t ed25519 -C "你的GitHub邮箱"
# 连按 3 次回车（passphrase 先留空）

cat ~/.ssh/id_ed25519.pub
```

复制输出的**完整一行**（`ssh-ed25519 AAAA... 邮箱`），然后：

1. 打开 **<https://github.com/settings/keys>**（账号设置，而非仓库设置）；
2. **New SSH key**；
3. Title 可任意填写，例如 `WSL2`；
4. Key type 选择 **Authentication Key**；
5. 粘贴后选择 **Add SSH key**（可能要求输入密码或完成 2FA）。

验证：

```bash
ssh -T git@github.com
```

**预期结果**：

```
Hi 你的用户名! You've successfully authenticated, but GitHub does not provide shell access.
```

> 常见问题：误入仓库的 Settings（其中没有 SSH key 设置项）；
> 或将 key 添加到其他 GitHub 账号，此时会显示 `Hi 别人!`。

### 2.4 队友：克隆仓库

```bash
cd ~
git clone git@github.com:qingqiu-cmd/asterinas-ptrace.git asterinas
cd ~/asterinas
```

**预期结果**：看到 `kernel/`、`ostd/`、`test/`、`docs/` 等目录。

首次 clone 若出现以下提示：

```
The authenticity of host 'github.com (...)' can't be established.
Are you sure you want to continue connecting (yes/no/[fingerprint])?
```

输入 `yes` 并回车。

### 2.5 队友：配置提交身份与钩子（重要）

```bash
git config user.name  "你的名字"
git config user.email "你的GitHub邮箱"
git config core.hooksPath .githooks
```

上述三条命令的作用：

| 命令 | 作用 |
|---|---|
| `user.name` / `user.email` | 使提交显示姓名；邮箱须与 GitHub 账号一致 |
| `core.hooksPath .githooks` | 启用仓库中的 `pre-push` 钩子：**禁止直接 push `main`** |

验证：

```bash
git config --get core.hooksPath      # 应输出 .githooks
ls -l .githooks/pre-push             # 应有这个文件，且有 x 权限
```

> 钩子须在**每个 clone 中单独设置**，不会自动同步；
> 更换计算机或重新 clone 后均须再次执行。

### 2.6 验证清单（共 5 条，全部通过后继续）

```bash
cd ~/asterinas
git status -sb                        # 期望：## main...origin/main，无改动
git log --oneline -3                  # 期望：看到 docs(team)... 等提交
git remote -v                         # 期望：origin 指向 qingqiu-cmd/asterinas-ptrace
git config --get core.hooksPath       # 期望：.githooks
ssh -T git@github.com                 # 期望：Hi 你的用户名!
```

也可使用一条命令完成上述检查：

```bash
./tools/team/preflight.sh
```

该脚本会逐项检查上述内容，并输出通过或未通过标记。**全部通过后再继续。**

---

## 3. 仓库结构：阅读顺序与职责划分

### 3.1 目录结构（仅列出相关部分）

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

### 3.2 先读以下六份（按顺序）

| 顺序 | 文件 | 阅读目的 |
|---|---|---|
| 1 | 本文件 | 当前正在阅读 |
| 2 | [README.md](README.md) | 三人分工、全局功能与六周节奏 |
| 3 | [interfaces.md](interfaces.md) | **接口契约**：文件归属、两个接缝与字节格式 |
| 4 | [git-workflow.md](git-workflow.md) | Git 的完整说明（本文件为精简版） |
| 5 | [AI_PROMPTS.md](AI_PROMPTS.md) | 遇到困难时向 AI 提问的方式，以避免被“代写”误导 |
| 6 | [P1_GUIDE.md](P1_GUIDE.md)（仅 P1） | 从“看懂”到“写出 ATTACH”的步骤说明 + 沙盒练习 |

### 3.3 文件归属（简化版）

| 角色 | 主要文件 | 不得修改 |
|---|---|---|
| P1 | `ptrace/mod.rs`、`ptrace/util.rs`、`syscall/ptrace.rs` | `arch/x86/ptrace.rs`、`test/` |
| P2 | `arch/x86/ptrace.rs` | `ptrace/mod.rs` 的状态机 |
| P3 | `test/`、`tools/`、`docs/` | `kernel/` 下任何 `.rs` |

> 如需修改他人负责的文件，应先开 issue，由文件负责人修改；情况紧急时可由两人共同检查。
> 详见 [interfaces.md](interfaces.md) §1。

### 3.4 各角色的前置知识

| 角色 | 须掌握 | 先阅读 | 可暂不学习 |
|---|---|---|---|
| **P1** | 进程/线程、信号、阻塞与唤醒、锁 | `man 2 ptrace` 的 ATTACH/DETACH；Linux `kernel/ptrace.c` 的 `ptrace_attach/detach`；现有 `ptrace/mod.rs` 的 stop/resume | x86 寄存器的字节布局 |
| **P2** | C 的 struct 内存布局、x86-64 通用寄存器、`iovec` | `/usr/include/x86_64-linux-gnu/sys/user.h`；`elf.h` 的 `NT_*`；XSAVE 前 512 字节 | 进程调度、信号状态机 |
| **P3** | C 基础（fork/exec/wait）、`make`、看日志 | `man 2 ptrace`、`man 2 wait`；现有 `debugger.c`；`tools/sctrace/README.md` | 内核锁、Rust 所有权 |

**三人共同必读**：

1. `man 2 ptrace`（至少 ATTACH / DETACH / GETREGSET / SYSCALL 四节）；
2. [P1_GUIDE.md](P1_GUIDE.md) §3 的“老师与学生”部分；
3. [interfaces.md](interfaces.md) §2 的两个接缝。

---

## 4. 每日命令流程（需熟记）

### 4.1 开始一天的工作

```bash
cd ~/asterinas
git switch main
git pull --ff-only
git status -sb
```

**预期结果**：`## main...origin/main`，无未提交的改动。
若有改动，应先处理（提交或 `git restore`），不得在带未提交改动的工作区切换分支。

### 4.2 创建分支

```bash
git switch -c feat/p2-getregset
```

也可使用脚本（先切换到最新 `main`，再创建分支）：

```bash
./tools/team/start-task.sh feat p2-getregset
```

> 脚本要求工作区干净；存在未提交改动时会拒绝执行，应先提交或执行 `git restore`。

分支命名约定：

| 前缀 | 用途 | 例子 |
|---|---|---|
| `feat/` | 新功能 | `feat/p2-getregset` |
| `fix/` | 修 bug | `fix/p1-attach-race` |
| `test/` | 只加测试 | `test/p3-attach-basic` |
| `docs/` | 只改文档 | `docs/team-onboarding` |

> 分支名中应包含角色标识（p1/p2/p3），以便识别负责人。

### 4.3 开发期间的查看命令

```bash
git status            # 哪些文件改了
git diff              # 具体改了什么
git diff --stat       # 只统计行数
```

### 4.4 提交变更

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

### 4.5 推送分支

```bash
git push -u origin feat/p2-getregset
```

**预期结果**：

```
 * [new branch]      feat/p2-getregset -> feat/p2-getregset
branch 'feat/p2-getregset' set up to track 'origin/feat/p2-getregset'.
```

> 若被钩子拦截，说明当前正在向 `main` 推送；应检查当前分支：`git branch --show-current`。

### 4.6 在网页创建 PR

1. 打开 <https://github.com/qingqiu-cmd/asterinas-ptrace>；
2. 页面顶部将出现黄色提示条 **Compare & pull request**，选择该项；
3. 标题与 commit 信息一致；
4. 正文按模板填写：**做了什么 / 对应任务 / 如何验证 / 影响范围**；
5. 在右侧 **Reviewers** 中选择一名审阅者（轮转顺序：P1→P2→P3→P1）；
6. **Create pull request**。

### 4.7 担任审阅人

审阅时重点检查以下三项：

1. **能否编译，是否附有测试结果？**（仅称“应该可以”而无输出者，应要求补充）
2. **是否未经说明修改了他人的文件或接口？**
3. **是否包含 `unsafe`、构建产物或密钥？**

三种操作：

| 按钮 | 适用情形 |
|---|---|
| **Approve** | 没有问题，可以合并 |
| **Request changes** | 存在问题，必须修改 |
| **Comment** | 仅为提问或建议，不阻止合并 |

> 不应直接替对方修改代码，应由作者本人修改，以使其掌握相关改动。

### 4.8 合并（作者或审阅人均可）

- 选择 **Squash and merge**（将分支上的多条小提交压缩为一条，使 `main` 历史保持清晰）；
- 确认后选择 **Delete branch**。

### 4.9 收尾与同步

```bash
git switch main
git pull --ff-only
git branch -d feat/p2-getregset
```

### 4.10 `main` 更新后分支落后的处理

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

### 5.1 练习内容

通过一次完整的 **分支 → 提交 → 推送 → PR → 合并 → 收尾** 流程，将团队基础设施——`pre-push` 钩子（禁止直推 `main`）与供队友阅读的文档——合入 `main`。

### 5.2 选择该改动的原因

- **规模较小**：仅包含一个 shell 钩子与几份文档，不会影响内核；
- **具有实际作用**：后续任何直接推送 `main` 的行为都会被拦截；
- **便于验证**：推送 `main` 被拦截，推送分支被放行；
- **属于团队基础设施**：队友 clone 后即可使用，并可立即阅读本手册。

### 5.3 命令（在 `~/asterinas` 目录中执行）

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

### 5.4 网页操作步骤

1. 仓库页 → **Compare & pull request**；
2. 标题：`chore(team): add onboarding guide and pre-push hook`；
3. 正文按模板填写，验证部分写入以下两条命令的真实输出：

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

**预期结果**：最新一条为 `chore(team): add onboarding guide and pre-push hook`。

### 5.6 该练习的目的（5 条）

1. 完整执行一次流程，形成稳定的操作习惯，后续编写内核代码时无需再确认“下一步是什么”。
2. 验证钩子能够实际拦截直接推送 `main` 的操作。
3. 留下一个**范例 PR**，供后续参照编写描述与验证内容。
4. 提前发现环境问题（SSH、权限、换行符、钩子未安装），而非推迟到第三周。
5. 练习“查看 diff 并编写验证”，这是后续相互 review 内核代码的基础。

---

## 6. 冲突处理

冲突是指两人修改了**同一行**。Git 会在文件中标记如下：

```
<<<<<<< HEAD
你的版本
=======
对方的版本
>>>>>>> main
```

处理步骤如下：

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

处理规则：

- **分支由负责人自行解决**，不得由队友代为处理；
- 无法解决时，将 `git status` 与冲突文件发送到群内，由两人共同检查；
- 预防措施：每个文件对应唯一负责人、PR 保持较小、每天先执行 `git pull --ff-only`。

---

## 7. 常见报错对照表

| 报错 / 现象 | 原因 | 解决 |
|---|---|---|
| `Permission denied (publickey)` | SSH key 未正确配置或添加至错误账号 | 重新执行 §2.3；用 `ssh -T git@github.com` 查看返回的 `Hi 谁` |
| `Repository not found` | 仓库名错误、未接受邀请或账号不匹配 | 确认邀请已接受，且 URL 为 `qingqiu-cmd/asterinas-ptrace` |
| `git@github.com:<xxx>: No such file or directory` | 原样复制了文档中的 `<占位符>` | 删除尖括号并替换为真实内容 |
| `remote origin already exists` | 重复执行 `git remote add` | 用 `git remote -v` 查看，已存在则不再添加 |
| `Updates were rejected`（non-fast-forward） | 远端存在本地没有的提交 | 先执行 `git pull --ff-only` 再 push；不得使用 `--force` |
| `❌ 不允许直接 push 到 main` | 钩子已生效，当前位于 main 分支 | 先执行 `git switch -c feat/xxx` 再推送 |
| `src refspec main does not match any` | 尚无提交 | 先执行 `git commit` |
| `nothing to commit, working tree clean` | 无未提交改动 | 正常；用 `git log` 查看已提交内容 |
| `git status` 看不到刚改的文件 | 文件位于仓库之外（如 `/tmp`） | 确认 `pwd` 位于 `~/asterinas` |
| 文件无法修改 / `Permission denied` | Docker 中 `make` 生成文件的属主为 root | 在宿主机执行 `sudo chown -R $USER:$USER ~/asterinas` |
| `detected dubious ownership` | 仓库属主与当前用户不一致 | 按提示执行 `git config --global --add safe.directory <路径>` |
| 换行符全部改变 | WSL/Windows 的 CRLF | 执行 `git config --global core.autocrlf false`，然后重新 checkout |
| 提交作者为 root | 在容器中执行了 commit | 此后仅在宿主机 commit；已发生的使用 `git commit --amend --author=...` |
| 提交未显示头像 | 邮箱未验证或与账号不一致 | GitHub → Settings → Emails 验证 |
| `ssh: connect to host github.com port 22: Connection timed out` | 22 端口被封 | 使用 HTTPS + Token，或更换网络 |
| `Could not resolve hostname` | DNS/网络问题 | 更换网络；在 WSL 中尝试 `ping github.com` |
| `fatal: not a git repository` | 不在仓库目录中 | `cd ~/asterinas` |
| 想撤销未提交的修改 | — | `git restore 文件名` |
| 想撤销刚 commit 但未 push 的提交 | — | `git reset --soft HEAD~1`（保留改动） |
| 已经 push 后想撤销 | — | **不得 reset**，再提交一个修复 commit |

---

## 8. 禁止事项（违反即构成事故）

- 不得在 `kernel/` 中写 `unsafe`；
- 不得绕过 `check_alien_access_from`（权限门）；
- 不得为“通过”而修改测试脚本或删除 `blocklists`（移除时必须附 kselftest 证据）；
- 不得直接 push `main`；
- 不得提交 `target/`、`qemu.log`、`*.img`、`test/initramfs/build/`；
- 不得在仓库中放置密钥、token 或密码；
- 不得写“应该可以”“大概能过”，应贴出命令与输出，或明确标注“未验证”。

---

## 9. 求助顺序

1. 先在 §7 的报错表中查找；
2. 再查阅 [git-workflow.md](git-workflow.md) 的对应章节；
3. 向队友求助时，**一次性提供完整信息**：
   - 执行的命令（原样复制）；
   - 完整报错（不得只截取最后一行）；
   - `git status -sb` 的输出；
   - 预期目标。
4. 最后再咨询 AI / 老师。

---

## 10. 队长发送事项（按此执行）

### 10.1 发送前确认

- [ ] 两位队友的 GitHub 用户名已加入 **Settings → Collaborators**（权限 **Write**）
- [ ] `main` 上已包含 `docs/team/ONBOARDING.md`、`CHEATSHEET.md`、`AI_PROMPTS.md`
- [ ] 本地执行 `./tools/team/preflight.sh` 的结果全部通过

### 10.2 发送内容与顺序

| 顺序 | 发送内容 | 目的 |
|---|---|---|
| 1 | 仓库链接 | 先使队友能够打开 |
| 2 | “先读 ONBOARDING §2” | 加入流程 |
| 3 | “执行 `./tools/team/preflight.sh`，并将输出发送给我” | 远程判断环境是否正确 |
| 4 | 分工 + 第一个任务 + 前置知识 | 加入后立刻明确工作内容 |

**无需发送文件**：仓库为私有仓库，队友接受邀请后 clone 即可看到全部文档。
若 SSH 尚未配置完成，应先引导其阅读 §2.3。

### 10.3 三段可直接使用的消息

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

### 10.4 时间安排（以 12/20 倒排）

- **11/28（项目启动）**：发送消息 1 与消息 2，等待其自检通过；
- **11/29**：发送消息 3，认领 P2 / P3；
- **11/30**：各自创建第一条任务分支（`./tools/team/start-task.sh ...`），
  晚上 21:00 召开第一次站会；
- **12/02**：M1 ATTACH 停住；**12/04**：M2 DETACH + M3 GETREGSET；
- **12/18**：功能冻结；**12/19**：内核冻结；**12/20**：全部代码冻结与构建完成；**12/24**：提交完成（内部目标 12/23）。
