#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# 把 main 同步到比赛 GitLab 的 main 和 master 分支。
# 平台只支持 HTTPS，且按 master 分支归档。
#
# 用法：./tools/team/mirror.sh

set -eu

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
        echo "执行：git remote set-url gitlab https://..."
        exit 1
        ;;
esac

branch=$(git branch --show-current)
if [ "$branch" != "main" ]; then
    echo "当前分支是 $branch，请先 git switch main 再镜像。"
    exit 1
fi

if [ -n "$(git status --porcelain)" ]; then
    echo "工作区不干净，先提交："
    git status --short
    exit 1
fi

echo "推 main → gitlab master（平台按 master 归档，先推它让 master 成为默认分支）..."
git push gitlab main:master

echo "推 main → gitlab main ..."
git push gitlab main:main

echo
echo "完成。别忘了在比赛页面点“提交GitLab仓库”归档。"
