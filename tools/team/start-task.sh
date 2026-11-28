#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# 从最新 main 开一条任务分支。
# 用法：./tools/team/start-task.sh <feat|fix|test|docs|chore> <短名字>
# 例子：./tools/team/start-task.sh feat p2-getregset
#       → feat/p2-getregset

set -eu

if [ $# -ne 2 ]; then
    echo "用法：$0 <feat|fix|test|docs|chore> <短名字>"
    echo "例子：$0 feat p2-getregset"
    exit 2
fi

prefix=$1
name=$2

case "$prefix" in
    feat|fix|test|docs|chore) ;;
    *)
        echo "前缀只能是 feat / fix / test / docs / chore"
        exit 2
        ;;
esac

case "$name" in
    ''|*[!a-z0-9-]*)
        echo "短名字只能用小写字母、数字、连字符（例如 p2-getregset）"
        exit 2
        ;;
esac

branch="$prefix/$name"

if [ -n "$(git status --porcelain)" ]; then
    echo "工作区不干净，先提交或撤销："
    git status --short
    exit 1
fi

git switch main
git pull --ff-only
git switch -c "$branch"

echo
echo "已创建并切换到：$branch"
echo "下一步：写代码 → git add → git commit → git push -u origin $branch"
