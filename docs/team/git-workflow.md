# Git / GitHub 小白工作流

> 目标：三个人各写各的，不互相踩脚；每一行改动都能追溯到人、到任务、到验证命令。
> 这篇假设你会 `cd`、会 `git status`，其他都从零讲。

> ⚠️ **占位符警告（这次就栽在这里）**
> 命令里写成 `<你的用户名>`、`<文件名>` 的地方，`<` 和 `>` 只是**占位符的括号**，
> 真正执行时要**整个删掉**，换成实际内容。
> bash 会把 `<` 当成“输入重定向”、`>` 当成“输出重定向”，于是
> `git@github.com:<qingqiu-cmd>/...` 会被解释成“从文件 qingqiu-cmd 读输入”，
> 报 `qingqiu-cmd: No such file or directory`，命令根本没执行。
> **以后看到尖括号，先问：这是占位符，还是 shell 语法？**

---

## 0. 一次性准备（每个人，只做一次）

### 0.1 确认身份

```bash
git config --global user.name  "你的名字"
git config --global user.email "你的GitHub邮箱"
git config --global core.autocrlf false   # WSL 必备，防止换行符捣乱
```

> 邮箱必须和你 GitHub 账号的主邮箱一致，否则提交不会显示你的头像/贡献。

### 0.2 配 SSH key（推荐，一次配好不用再输密码）

```bash
ssh-keygen -t ed25519 -C "你的GitHub邮箱"
# 一路回车（密码可以留空）
eval "$(ssh-agent -s)"
ssh-add ~/.ssh/id_ed25519
cat ~/.ssh/id_ed25519.pub
```

把最后一行输出的 `ssh-ed25519 ...` 整段复制，然后：

**最快的方式：直接打开 <https://github.com/settings/keys>**（这是“账号设置”的钥匙页，
不是仓库页面里的 Settings）。点 **New SSH key**：

- Title：随便写，比如 `WSL2-asterinas`
- Key type：**Authentication Key**（不是 Signing Key）
- Key：粘贴整段 `ssh-ed25519 AAAA... 你的邮箱`
- 点 **Add SSH key**（可能要求输 GitHub 密码 / 2FA）

> 找不到入口的常见原因：进的是**仓库**的 Settings
> （`https://github.com/<你>/asterinas-ptrace/settings`），那里只有 Collaborators，
> 没有 SSH key。账号设置在右上角**头像 → Settings**，
> 左侧栏 `Access` 分组下的 `SSH and GPG keys`。
>
> 安全提醒：`id_ed25519.pub` 是**公钥**，贴到聊天里没关系；
> 不带 `.pub` 的 `id_ed25519` 是**私钥**，绝对不能发给任何人。
> 看到 `-----BEGIN OPENSSH PRIVATE KEY-----` 就立刻删掉并重新生成。

验证：

```bash
ssh -T git@github.com
# 看到 "Hi 你的用户名! You've successfully authenticated" 就成功
```

> 如果公司/学校网络封了 22 端口，改用 HTTPS + Token：
> GitHub → Settings → Developer settings → Personal access tokens →
> Fine-grained tokens → 勾选这个仓库的 `Contents: Read and write`。
> 之后 `git remote set-url origin https://$GH_USER@github.com/$GH_USER/asterinas-ptrace.git`，
> 提示密码时粘贴 token（先在终端里执行 `GH_USER=你的GitHub用户名`）。

---

## 1. 建私有仓库（队长做一次）

> 不要点 GitHub 的 “Fork” 按钮。Fork 出来的仓库不能设为私有。
> 正确做法：新建一个空仓库，把本地代码推上去。

1. GitHub 右上角 **+** → **New repository**；
2. Repository name：`asterinas-ptrace`；
3. 选 **Private**；
4. **不要**勾 “Add a README / .gitignore / license”（我们本地已经有了）；
5. Create repository。

---

## 2. 把本地仓库接到私有远端（队长做一次）

当前 `origin` 指向星绽官方仓库，先把它改名成 `upstream`（以后同步用），
再把你的私有仓库设为 `origin`：

```bash
cd /home/oscamp/asterinas

# 先把用户名放进变量：以后改一处就行，也不会再被尖括号坑
GH_USER=qingqiu-cmd          # ← 改成你的 GitHub 用户名，不要加 < >

git remote rename origin upstream
git remote add origin git@github.com:$GH_USER/asterinas-ptrace.git

# 检查
git remote -v
# origin    git@github.com:qingqiu-cmd/asterinas-ptrace.git (fetch/push)
# upstream  https://github.com/asterinas/asterinas (fetch/push)
```

先把工作区里的文档提交掉（这就是你们的第一次提交）：

```bash
git status                 # 应该看到 docs/、PROJECT_JOURNAL.md、.github/，以及被修改的 .gitignore
git add .gitignore docs/team PROJECT_JOURNAL.md \
        .github/pull_request_template.md .github/ISSUE_TEMPLATE/task.md
git commit -m "docs(team): add three-person collaboration workflow"
```

推上去（第一次带 `-u`，以后直接 `git push`）：

```bash
git push -u origin main
```

> 仓库历史只有 ~22MB，第一次推送很快，不用担心。

---

## 3. 拉人 + 保护 main（队长做一次）

### 3.1 邀请队友

仓库页 → **Settings** → **Collaborators** → **Add people** → 输入队友的 GitHub 用户名或邮箱 → 角色选 **Write**。

队友会收到邮件，点接受。

### 3.2 “保护 main”：免费私有仓库做不到，用本地钩子兜底

**先说事实**：GitHub 免费个人账号的**私有**仓库，
服务端的分支保护规则会显示 `Not enforced`
（“won't be enforced until you move to GitHub Team or Enterprise”）。
所以点 “Add rule” 只是摆设，技术上加不了锁。

> 如果弹出 **“Convert to ruleset / Create 2 rulesets”**，点 **Cancel**。
> 那只是把旧规则换个地方存，**不会**解除私有仓库的执行限制，
> 还会把它拆成 `main-1` / `main-2` 两个看不懂的规则。

三个选择：

| 方案 | 成本 | 效果 | 建议 |
|---|---|---|---|
| **A. 保持私有 + 本地 `pre-push` 钩子** | 0 | 在本地拦住直推 `main`（可用 `--no-verify` 绕过） | ✅ 推荐 |
| B. 把仓库改成 Public | 0 | 服务端保护立即生效 | 比赛允许公开时可用 |
| C. 升级 GitHub Team / Enterprise | 付费 | 服务端保护生效 | 没必要 |

**方案 A 的做法**（仓库里已经放好 `.githooks/pre-push`）。
每个 clone 执行一次：

```bash
git config core.hooksPath .githooks
```

确认：

```bash
git config --get core.hooksPath     # 应输出 .githooks
```

之后直接 `git push` 到 `main` 会被拦：

```
❌ 不允许直接 push 到 main（origin）。
   请新建分支并开 PR：git switch -c feat/your-task
```

> 这只是“防手滑”，不是安全机制：`git push --no-verify` 可以绕过。
> 真正的规矩还是“分支 + PR + 一个人 review”。

> 不要开 “Require status checks”：星绽的 CI 很重，私有仓库跑不起，会把自己卡死。
> 我们用“本地跑 `make check` + 回归”代替，把结果贴在 PR 里。

---

## 4. 队友第一次拿到代码（每个人）

```bash
# 队长（建仓库的人）的用户名
CAPTAIN=qingqiu-cmd          # ← 改成队长的 GitHub 用户名，不要加 < >

git clone git@github.com:$CAPTAIN/asterinas-ptrace.git
cd asterinas-ptrace

git config user.name  "你的名字"
git config user.email "你的GitHub邮箱"

# 加官方仓库，方便以后看上游改动（可选）
git remote add upstream https://github.com/asterinas/asterinas

# 安装“禁止直推 main”的本地钩子（每个 clone 一次）
git config core.hooksPath .githooks
```

然后按 `docs/team/README.md` §8 开始第一周。

---

## 5. 日常循环（每天照做）

```bash
# 1) 回到最新 main
git switch main
git pull --ff-only

# 2) 开一条新分支（名字 = 角色 + 做什么）
git switch -c feat/p1-attach

# 3) 写代码……随时看自己改了啥
git status
git diff

# 4) 提交（小步提交，一次一件事）
git add 你改的文件        # 不要习惯性 git add .
git commit -m "feat(ptrace): find tracee by tid for ATTACH"

# 5) 推上去
git push -u origin feat/p1-attach

# 6) 打开 GitHub，点 “Compare & pull request”
```

### 分支命名

| 前缀 | 用途 | 例子 |
|---|---|---|
| `feat/` | 新功能 | `feat/p2-getregset` |
| `fix/` | 修 bug | `fix/p1-attach-race` |
| `test/` | 只加测试 | `test/p3-attach-basic` |
| `docs/` | 只改文档 | `docs/team-interface` |

### 提交信息

格式：`类型(范围): 一句话`。范围用 `ptrace` / `regset` / `test` / `tools` / `team`。

```
feat(ptrace): implement PTRACE_ATTACH skeleton
fix(ptrace): reject attaching to self
test(ptrace): add attach_basic regression case
docs(team): freeze regset interface
```

> 一条 commit 只做一件事。如果一句话里出现“顺便”，就拆成两条。

---

## 6. PR 怎么写、怎么合

### 6.1 作者

1. 点 **Compare & pull request**；
2. 标题和 commit 一样风格；
3. 正文会自动带出 `.github/pull_request_template.md`，逐项填：
   - 做了什么
   - 对应任务编号（P1-1 等）
   - **怎么验证的：贴命令和输出**（不能只写“应该可以”）
   - 影响谁（有没有改接口、有没有改别人的文件）
4. 右边 **Reviewers** 选一个人（轮转：P1→P2→P3→P1）；
5. 等 review。

### 6.2 评审者

只看三件事：

1. 能不能编译 / 测试有没有贴输出；
2. 有没有偷偷改别人的文件或接口；
3. 有没有 `unsafe`、有没有提交构建产物。

评论用 “Request changes” 或 “Approve”。**不要直接帮对方改代码**，让对方自己改。

### 6.3 合并

- 用 **Squash and merge**（把一堆小 commit 压成一条，历史干净）；
- 合并后删掉远程分支（GitHub 会提示 Delete branch）。

作者本地收尾：

```bash
git switch main
git pull --ff-only
git branch -d feat/p1-attach
```

---

## 7. 冲突怎么办（最常见，不要怕）

冲突 = 两个人改了同一行。Git 会在文件里画上：

```
<<<<<<< HEAD
你的版本
=======
对方的版本
>>>>>>> main
```

处理步骤：

```bash
git switch main
git pull --ff-only

git switch feat/你的分支
git merge main          # 这一步会告诉你哪些文件冲突

# 用编辑器打开冲突文件，保留正确的内容，删掉 <<<<<<< ======= >>>>>>> 三行标记
git add 冲突的文件
git commit              # 直接用默认的 merge 信息
git push
```

> 规则：**谁的分支谁解决冲突**。不要让队友帮你解。
> 实在解不了，把 `git status` 和冲突文件贴到群里，两个人一起看。

预防冲突的最好办法：

- 一个文件一个主人（见 `interfaces.md` §1）；
- PR 小一点（< 300 行）；
- 每天开始前先 `git pull --ff-only`；
- 合并顺序：P1（内核）→ P2（ABI）→ P3（测试/工具）。

---

## 8. 日志怎么写（每个人，每个 PR）

文件：`docs/team/journal/p1.md` / `p2.md` / `p3.md`（**一人一个，永远不要共用**）。

每个 PR 追加一节，5 行就够：

```markdown
## 2026-12-03 · P1 · ATTACH 骨架

- 目标：attach 一个子进程，等它停在 SIGSTOP
- 改了什么：`syscall/ptrace.rs` 加 ATTACH 分支；`ptrace/mod.rs` 加 `attach_by_tid`
- 怎么验证：`make run_kernel AUTO_TEST=regression`，`process` 目录输出 `attach_basic PASS`
- 问题/根因：第一次忘了在 `set_tracer` 前查 `already traced`，重复 attach 没返回 EPERM
- 下一步：DETACH + 注入信号
```

根目录 `PROJECT_JOURNAL.md` 只放一张索引表，由 P3 每周更新一次，
**不要每个人都去改它**（否则每次都要冲突）。

---

## 9. 每周五 30 分钟同步会（雷打不动）

1. **每人 3 分钟 Demo**：跑一条命令，把输出投屏。不许只说“写完了”。
2. **接口变了没**：对照 `interfaces.md`，有人改签名就现在说。
3. **红 / 黄 / 绿**：本周任务分别是完成 / 部分 / 卡住。
4. **下周第一件事**：每人说一个，当场记成 issue。
5. **合并顺序**：确认下周谁先合。

---

## 10. 常见坑（都是新手会踩的）

| 现象 | 原因 | 怎么办 |
|---|---|---|
| 文件改不动、提示 Permission denied | 容器里 `make` 生成的文件属主是 root | 在**宿主机**执行 `sudo chown -R $USER:$USER /home/oscamp/asterinas` |
| `git status` 里出现 `target/`、`qemu.log` | 构建产物 | 不要 `git add .`；这些已在 `.gitignore` 里，出现说明你 `-f` 强加了 |
| push 被拒绝（non-fast-forward） | 远端有你没有的提交 | `git pull --ff-only` 后再 push；不要 `--force` |
| 提交作者显示成 root | 在容器里 commit 了 | 以后只在宿主机 commit；已发生的用 `git commit --amend --author=...` |
| 换行符全变了 | Windows/WSL 的 CRLF | `git config --global core.autocrlf false`，然后重新 checkout |
| 不小心 commit 了密码/token | — | 立刻在 GitHub 吊销 token；用 `git filter-repo` 清历史（找队长） |
| 想撤销还没 commit 的修改 | — | `git restore 文件名` |
| 想撤销刚 commit 还没 push 的 | — | `git reset --soft HEAD~1`（保留改动） |
| 已经 push 了想撤销 | — | **不要 reset**，再提交一个修复 commit |

---

## 11. 一页速查

```bash
git status                     # 我现在在哪、改了啥
git switch main                # 回主线
git pull --ff-only             # 拿最新
git switch -c feat/xxx         # 开新分支
git add 文件名                 # 挑选要提交的文件
git commit -m "type(scope): ..."
git push -u origin feat/xxx    # 第一次推这条分支
git log --oneline -5           # 最近 5 条
git diff main...HEAD           # 我的分支和 main 差什么
```
