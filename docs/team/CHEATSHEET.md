# 一页命令卡（贴在终端旁边）

> 完整说明见 [ONBOARDING.md](ONBOARDING.md)；分工见 [README.md](README.md)；接口见 [interfaces.md](interfaces.md)；AI 提示词见 [AI_PROMPTS.md](AI_PROMPTS.md)。

## 心智模型

```
改文件 --git add--> 暂存区 --git commit--> 本地 --git push--> GitHub --PR--> main
          git status 看这里          git log 看这里        浏览器看这里
```

## 完整流程（8 步）

| # | 步骤 | 命令 / 操作 |
|---|---|---|
| 1 | 同步 main | `git switch main` → `git pull --ff-only` |
| 2 | 开分支 | `./tools/team/start-task.sh feat p2-getregset` |
| 3 | 改代码 | 编辑器 |
| 4 | 看改了什么 | `git status` → `git diff` |
| 5 | 提交 | `git add 文件名` → `git commit -m "feat(regset): ..."` |
| 6 | 推分支 | `git push -u origin feat/p2-getregset` |
| 7 | 开 PR | 网页：Compare → Create → **Squash and merge** → Delete |
| 8 | 收尾 | `git switch main` → `git pull --ff-only` → `git branch -d feat/p2-getregset` |

## 一键工具（在仓库根目录）

```bash
./tools/team/preflight.sh                        # 自检：SSH、钩子、身份、remote
./tools/team/start-task.sh feat p2-getregset     # 从最新 main 开分支（要求工作区干净）
./tools/team/mirror.sh                           # 推 main 到比赛 GitLab 的 main + master
```

## 每天开始（3 条）

```bash
cd ~/asterinas-ptrace
git switch main
git pull --ff-only
```

## 干活（6 条）

```bash
git switch -c feat/p2-getregset     # 1. 开分支（p1/p2/p3 + 做什么）
# 写代码
git status                          # 2. 看改了哪些
git diff                            # 3. 看具体改动
git add 文件名                       # 4. 只加自己的文件
git commit -m "feat(regset): add NT_PRSTATUS read"   # 5. 提交
git push -u origin feat/p2-getregset                 # 6. 推分支
```

## 开 PR（网页 4 步）

1. 仓库页 → **Compare & pull request**
2. 标题 = commit 信息；正文填 **做了什么 / 任务编号 / 怎么验证 / 影响谁**
3. Reviewers 选一个人
4. **Create pull request**

## 合并（网页 3 步）

1. 等 reviewer **Approve**
2. **Squash and merge** → **Confirm merge**
3. **Delete branch**

## 合并后收尾（3 条）

```bash
git switch main
git pull --ff-only
git branch -d feat/p2-getregset
```

## Reviewer 只看三件事

1. 能编译吗？**测试输出贴了吗**？
2. 有没有改别人的文件 / 接口？
3. 有没有 `unsafe`、构建产物、密钥？

## 出错了先看这几条

| 现象 | 一句解法 |
|---|---|
| `Permission denied (publickey)` | `ssh -T git@github.com` 看是不是 `Hi 你` |
| `Repository not found` | 接受邀请了吗？URL 对吗？ |
| `❌ 不允许直接 push 到 main` | 你在 main 上，`git switch -c feat/xxx` |
| `Updates were rejected` | 先 `git pull --ff-only`，不要 `--force` |
| `nothing to commit` | 正常；用 `git log` 看已提交的 |
| 文件改不动 | 宿主机 `sudo chown -R $USER:$USER ~/asterinas` |

## 三个不要

1. 不要 `git add .`（会加进不该加的东西）
2. 不要 `git push --force`
3. 不要在 Docker 容器里 `git commit`（作者会变成 root）

## 三个一定要

1. 每天先 `git pull --ff-only`
2. 一个 PR 只做一件事，描述里贴验证命令
3. 合并后删分支、同步 main
