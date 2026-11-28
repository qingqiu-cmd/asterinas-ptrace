# 5 分钟 Demo 脚本（12/21 定稿，12/22 录屏）

> 目标：不看代码的人，5 分钟内相信“星绽的 ptrace 真的能被 GDB/strace 用”。
> 原则：**每一步都有兜底**；现场失败就切兜底，不要卡住。
> 录屏前把这份脚本从头到尾跑一遍，把实际输出填进“预期”。

---

## 0. 录屏前检查（5 分钟）

- [ ] QEMU 能启动：`make run_kernel` 进得去
- [ ] guest 里有 `gdb`、`strace`（`gdb --version` / `strace -V`）
- [ ] 终端字号 ≥ 18，背景纯色，关掉通知
- [ ] 分辨率 1920×1080，录屏软件 30fps
- [ ] 提前把要跑的命令写在 `demo.sh` 里，避免现场打字
- [ ] 准备一段“如果 GDB 挂了”的备用录屏（我们的 tracer）

---

## 1. 开场（0:00–0:30）

**画面**：标题页 + 一句话。

**旁白**：

> 星绽是一个用 Rust 写的 Linux 兼容内核。GDB 和 strace 都依赖 `ptrace`。
> 我们补上了星绽缺失的 `ATTACH`、`DETACH`、`GETREGSET`，
> 让真实的调试器能在星绽上工作。

**兜底**：如果时间紧，这段可以只留标题 + 一句旁白。

---

## 2. GDB：attach → 断点 → 单步 → 寄存器 → detach（1:00–2:30）

### 2.1 准备目标程序

```bash
# guest 内
cat > /tmp/demo.c <<'EOF'
#include <stdio.h>
#include <unistd.h>
int counter = 0;
void bump(void) { counter++; }
int main(void) {
    for (;;) { bump(); sleep(1); }
}
EOF
gcc -g -O0 -no-pie -o /tmp/demo /tmp/demo.c
/tmp/demo &
echo "PID=$!"
```

**预期**：打印 `PID=...`。

### 2.2 attach + 断点

```bash
gdb -q -p <PID>
(gdb) break bump
(gdb) continue
```

**预期**：GDB 停在 `bump`，显示 `Breakpoint 1, bump () at demo.c:4`。

### 2.3 看寄存器 / 内存 / 单步

```bash
(gdb) info registers rip rsp
(gdb) x/4i $rip
(gdb) stepi
(gdb) info registers rip
(gdb) detach
(gdb) quit
```

**预期**：`rip` 变化；`detach` 后目标进程继续跑。

### 2.4 兜底

如果 GDB 起不来（缺 syscall / 终端问题）：

- 切到我们自己的 tracer：`./demo-tracer <PID>`，打印同样的
  `attach / stop / regs / step / detach` 流程；
- 旁白：“GDB 的 ABI 我们已经对齐，这里用我们的小工具演示同一组 request。”

---

## 3. strace：跟踪 `openat`（2:30–3:30）

### 3.1 直接跟踪

```bash
# guest 内
strace -e trace=openat -o /tmp/trace.log /bin/cat /etc/hostname
head -5 /tmp/trace.log
```

**预期**：看到 `openat(AT_FDCWD, "/etc/hostname", O_RDONLY...)`。

### 3.2 接 sctrace（宿主机）

把 `trace.log` 拷到宿主机，跑：

```bash
tools/sctrace.sh book/src/kernel/linux-compatibility/syscall-flag-coverage/process-and-thread-management/ptrace.scml \
  --input /tmp/trace.log
```

> 这里用 `ptrace.scml` 只是演示“日志能被工具消费”；
> 真正要判定的是目标程序用到的 syscall 是否被星绽支持。

**预期**：sctrace 输出匹配/未匹配的 syscall 列表。

### 3.3 兜底

如果 `strace -p` 或 `strace` 启动失败：

- 用我们的 tracer 输出 strace 兼容格式，再喂给 sctrace；
- 旁白：“工具链是同一个闭环，只是生产者换成了我们的 tracer。”

---

## 4. 安全：非祖先 attach 被拒（3:30–4:15）

```bash
# guest 内
cat > /tmp/sibling.c <<'EOF'
#include <stdio.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <errno.h>
#include <string.h>
int main(void) {
    pid_t p = fork();
    if (p == 0) { pause(); }
    sleep(1);
    if (ptrace(PTRACE_ATTACH, p, 0, 0) == -1)
        printf("attach failed: %s\n", strerror(errno));
    else
        printf("attach succeeded (unexpected)\n");
    return 0;
}
EOF
gcc -o /tmp/sibling /tmp/sibling.c
/tmp/sibling
```

**预期**：`attach failed: Operation not permitted`（`EPERM`），因为 Yama scope=1
只允许祖先 attach。

再展示：

```bash
grep -rn "unsafe" kernel/core/src --include=*.rs | wc -l
```

**预期**：`0`（`kernel/` 里没有 `unsafe`）。

---

## 5. 证据与收尾（4:15–5:00）

**画面**：表格。

| 证据 | 结果 |
|---|---|
| 回归测试 | 24 个基线 + N 个新增，全绿 |
| kselftest | `x86:ptrace_syscall_64`（通过 / 部分通过 + 原因） |
| 差分 | 5 个场景，X 个一致、Y 个已知差异 |
| 性能 | attach 延迟 / stop→cont 往返（表） |

**旁白**：

> 局限：clone 家族事件、硬件观察点、LISTEN 还没做，
> 已经写进设计文档的“未来工作”。谢谢。

---

## 6. 录屏后

- [ ] 视频 ≤ 5 分钟，有字幕/旁白；
- [ ] 上传到可公开访问的位置（B 站/YouTube/网盘直链，按平台要求）；
- [ ] 把链接填进根目录 `README.md` 顶部的“演示视频”；
- [ ] 用无痕窗口点一次链接，确认不需要登录。
