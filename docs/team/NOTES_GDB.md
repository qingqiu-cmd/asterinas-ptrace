# GDB 进 guest 记录（M4 前置，2026-12-15）

> 这一页把 GDB 调研的结论放在一起：怎么进 guest、验证到哪一步、还差什么。
> 细节见 `journal/p1.md` 的 12/15 条目、`docs/competition/DEMO_SCRIPT.md`。

## 1. 结论

- carrier 用 initramfs：在 `test/initramfs/nix/initramfs.nix` 里加 nixpkgs 的 GDB，再 `cp` 进 `/bin`（和 P3 加 strace 的路子一样）。
- 版本：固定的 nixpkgs 里是 **gdb-17.2**。
- 12/15 实测已经通过：guest 里 `gdb --version`、attach、断点、`info registers`、`stepi`、`detach`。
- GDB 17.2 的 attach 用的是 **`PTRACE_ATTACH`**（`gdb/linux-nat.c:1077`），`PTRACE_SEIZE` 只在注释里（`:2030`）——P1-5 的 SEIZE 不是 GDB attach 的前置。
- guest 里没有 gcc；demo 目标要预编译（`test/initramfs/nix/demo.c`，`-g -no-pie`）。

## 2. 改了什么

分支 `research/gdb-in-guest`：

- `test/initramfs/nix/initramfs.nix`：
  - `gdb = pkgs.gdb;`（默认包，从 Nix cache 拉，不源码编）；
  - `demo` 派生：用 nixpkgs 的 gcc 编 `demo.c`（`-g -O0 -no-pie`）；
  - `all_pkgs` 加 `gdb`、`demo`，并把两个二进制 `cp` 到 `/bin`；
  - 额外 `cp -r ${gdb} $out/nix/store/`：GDB 的 share/python 在它自己的 store path 上，闭包循环会跳过 `all_pkgs` 里的包。
- `test/initramfs/nix/demo.c`：一个 `bump()` 循环的 demo 目标。

## 3. 怎么验证（容器 + guest）

容器里（只在容器里编）：

```bash
cd /root/asterinas
make kernel ENABLE_REGRESSION_TEST=true
make run_kernel ENABLE_REGRESSION_TEST=true
```

guest 里：

```sh
gdb --version
/bin/demo &
gdb -q -batch -ex "file /bin/demo" -ex "attach $!" -ex "break bump" -ex "continue" \
  -ex "info registers rip rsp" -ex "stepi" -ex "info registers rip" -ex "detach" -ex "quit"
```

12/15 实测输出（节选）：

```text
Breakpoint 1 at 0x40112a: file ./demo.c, line 9.
Breakpoint 1, bump () at ./demo.c:9
rip            0x40112a            0x40112a <bump+4>
...
rip            0x401131            0x401131 <bump+11>
[Inferior 1 (process 22) detached]
```

## 4. 关键判断 / 坑

- **默认包还是最小 override**：默认 `pkgs.gdb` 能从 cache 拿（不编译），closure 338MB；最小 override（`pythonSupport=false; withTui=false; enableDebuginfod=false`）closure 168MB，但要源码编约 15 分钟（GMP/MPFR 关不掉，关了 configure 会失败）。选了默认，先让 M4 跑起来。
- **GDB 的数据目录**：只 `cp` 二进制不够。第一次跑出
  `Python Exception ... gdb._execute_unwinders function is missing`；
  补 `cp -r ${gdb} $out/nix/store/` 后消失。
- **demo 路径**：加 `-fdebug-prefix-map=$PWD=.`，GDB 显示 `./demo.c:9`，不是 `/nix/store/...`。
- **ISO 体积**：无 gdb 101982 扇区 → 默认 gdb + demo 166134（扇区 2KB）。
- `make run_kernel AUTO_TEST=regression` 还是会在 exfat 的 `setup_prepare` 停住（老问题，与 GDB 无关）；guest 里手动跑。

## 5. 还没做

- 交互式 `gdb -q -p <PID>` 跑一遍、录屏（batch 已经通过）；
- GDB 的 `run` 路径（PTRACE_TRACEME/exec）没测；demo 用的是 attach；
- 和 P3 的 `feat/p3-W1D2strace` 撞同一个 `initramfs.nix`，合并时要排一下；
- 之后才是 strace（M5）、kselftest（M6）。
