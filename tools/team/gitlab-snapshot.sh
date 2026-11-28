#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# 把当前工作树打成一个“不含上游历史”的快照，推到比赛 GitLab 的 master/main。
#
# 用途：Asterinas 的历史提交里有旧的 Git LFS 指针，而本地没有 LFS 对象，
# GitLab 的 pre-receive 钩子会拒收整段历史。快照只包含当前文件，不含旧指针。
#
# 用法：
#   ./tools/team/gitlab-snapshot.sh "snapshot: 12/06 周会"
#
# 说明：
# - 会把当前**未提交**的改动也包含进快照（这正是我们想要的）；
# - 不会切换分支，不会改动工作树；
# - 会清空暂存区（git reset），但工作树内容不变；
# - 第一次创建 master，之后每次快照的 parent 是上一次快照，历史线性增长。

set -eu

msg=${1:-"snapshot: $(date '+%Y-%m-%d %H:%M')"}

if ! git remote get-url gitlab >/dev/null 2>&1; then
    echo "没有 gitlab 远端。先执行："
    echo "  git remote add gitlab https://<GitLab 主机>/<命名空间>/<项目>.git"
    exit 1
fi

url=$(git remote get-url gitlab)
case "$url" in
    https://*) ;;
    *)
        echo "GitLab 只支持 HTTPS，当前 remote 是：$url"
        exit 1
        ;;
esac

echo "收集当前工作树 ..."
git add -A
tree=$(git write-tree)

if parent=$(git rev-parse --verify -q refs/heads/gitlab-snapshot); then
    commit=$(printf '%s\n' "$msg" | git commit-tree "$tree" -p "$parent")
else
    commit=$(printf '%s\n' "$msg" | git commit-tree "$tree")
fi

git update-ref refs/heads/gitlab-snapshot "$commit"

# 恢复暂存区到 HEAD；工作树不动
git reset -q

echo "快照 commit：$commit"
echo
echo "推送 master ..."
git push gitlab "$commit:refs/heads/master"

echo "推送 main ..."
git push gitlab "$commit:refs/heads/main"

echo
echo "完成。12/23 记得在比赛页面点“提交GitLab仓库”。"
