#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# 队友环境自检：只读，不修改任何东西。
# 用法：./tools/team/preflight.sh

set -u

fail=0
ok() { printf '✅ %s\n' "$1"; }
ng() { printf '❌ %s\n' "$1"; fail=1; }
info() { printf 'ℹ️  %s\n' "$1"; }

printf '== 星绽 ptrace 团队环境自检 ==\n\n'

if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    ng "当前目录不是 git 仓库，请先 cd 到 asterinas-ptrace"
    exit 1
fi
ok "仓库：$(git rev-parse --show-toplevel)"

name=$(git config user.name || true)
email=$(git config user.email || true)
if [ -n "$name" ]; then
    ok "user.name = $name"
else
    ng "没设 user.name（git config user.name 你的名字）"
fi
if [ -n "$email" ]; then
    ok "user.email = $email"
else
    ng "没设 user.email（要和 GitHub 账号一致）"
fi

url=$(git remote get-url origin 2>/dev/null || true)
case "$url" in
    *qingqiu-cmd/asterinas-ptrace*) ok "origin = $url" ;;
    *) ng "origin 不对：${url:-（没有 origin）}" ;;
esac

hooks=$(git config --get core.hooksPath || true)
if [ "$hooks" = ".githooks" ] && [ -x .githooks/pre-push ]; then
    ok "钩子已启用（core.hooksPath=.githooks）"
else
    ng "钩子没启用，执行：git config core.hooksPath .githooks"
fi

if ssh -o BatchMode=yes -o StrictHostKeyChecking=accept-new \
    -o ConnectTimeout=10 -T git@github.com 2>&1 |
    grep -q "successfully authenticated"; then
    ok "SSH 能连 GitHub"
else
    ng "SSH 连不上 GitHub（检查 ~/.ssh 和 github.com/settings/keys）"
fi

branch=$(git branch --show-current)
if [ "$branch" = "main" ]; then
    ok "当前在 main"
else
    info "当前分支：$branch（不是 main，正常）"
fi

if [ -z "$(git status --porcelain)" ]; then
    ok "工作区干净"
else
    info "工作区有未提交改动："
    git status --short
fi

printf '\n'
if [ "$fail" -eq 0 ]; then
    printf '全部通过，可以开始干活了。\n'
else
    printf '有 ❌，按提示修完再跑一次。\n'
    exit 1
fi
