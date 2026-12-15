# GDB 进 guest 记录（M4 前置，2026-12-15）

> 这一页把 GDB 调研的结论放在一起：怎么进 guest、验证到哪一步、还差什么。
> 细节见 `journal/p1.md` 的 12/15 条目、`docs/competition/DEMO_SCRIPT.md`。

## 1. 结论

- carrier 用 initramfs：在 `test/initramfs/nix/initramfs.nix` 里加 nixpkgs 的 GDB，再 `cp` 进 `/bin`（和 P3 加 strace 的路子一样）。
- 版本：固定的 nixpkgs 里是 **gdb-17.2**。
- 12/15 实测已经通过：guest 里 `gdb --version`、attach、断点、`info registers`、`stepi`、`detach`；交互式 `gdb -q -p` 和 `run` 路径也通过（12/15 15:2x）。
- GDB 17.2 的 attach 用的是 **`PTRACE_ATTACH`**（`gdb/linux-nat.c:1077`），`PTRACE_SEIZE` 只在注释里（`:2030`）——P1-5 的 SEIZE 不是 GDB attach 的前置。
- guest 里没有 gcc；demo 目标要预编译（`test/initramfs/nix/demo.c`，`-g -no-pie`）。
- strace：cherry-pick 了 P3 的 `feat/p3-W1D2strace`；guest 里 `strace -V` 是 7.1，`strace -p` 能 attach 到 `/bin/demo` 打印 `clock_nanosleep` 后 detach。

## 2. 改了什么

分支 `research/gdb-in-guest`：

- `test/initramfs/nix/initramfs.nix`：
  - `gdb = pkgs.gdb;`（默认包，从 Nix cache 拉，不源码编）；
  - `demo` 派生：用 nixpkgs 的 gcc 编 `demo.c`（`-g -O0 -no-pie`）；
  - `all_pkgs` 加 `gdb`、`demo`，并把两个二进制 `cp` 到 `/bin`；
  - 额外 `cp -r ${gdb} $out/nix/store/`：GDB 的 share/python 在它自己的 store path 上，闭包循环会跳过 `all_pkgs` 里的包。
- `test/initramfs/nix/demo.c`：一个 `bump()` 循环的 demo 目标。
- strace：cherry-pick P3 的 `feat/p3-W1D2strace`（`all_pkgs` 加 `pkgs.strace`，`cp` 进 `/bin`）。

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

- 交互式 `gdb -q -p <PID>` 也通过（12/15 15:2x）：`break bump` / `continue` / `info registers` / `stepi` / `detach`。
- GDB 的 `run` 路径（`file /bin/demo; break bump; run`）也通过：命中断点、`info registers`、`detach`。

strace 也是同样的环境：

```sh
strace -V
strace -p $PID -o /tmp/strace.log &
sleep 2; kill -TERM $!
head -5 /tmp/strace.log
```

12/15 实测：`strace -- version 7.1`；`strace: Process 23 attached`；日志第一行
`clock_nanosleep(CLOCK_REALTIME, 0, {tv_sec=1, tv_nsec=0}, ...) = 0`；2 秒后 `detached`。

## 4. 关键判断 / 坑

- **默认包还是最小 override**：默认 `pkgs.gdb` 能从 cache 拿（不编译），closure 338MB；最小 override（`pythonSupport=false; withTui=false; enableDebuginfod=false`）closure 168MB，但要源码编约 15 分钟（GMP/MPFR 关不掉，关了 configure 会失败）。选了默认，先让 M4 跑起来。
- **GDB 的数据目录**：只 `cp` 二进制不够。第一次跑出
  `Python Exception ... gdb._execute_unwinders function is missing`；
  补 `cp -r ${gdb} $out/nix/store/` 后消失。
- **demo 路径**：加 `-fdebug-prefix-map=$PWD=.`，GDB 显示 `./demo.c:9`，不是 `/nix/store/...`。
- **ISO 体积**：无 gdb 101982 扇区 → 默认 gdb + demo 166134 → 再加 strace 166742（扇区 2KB）。
- `make run_kernel AUTO_TEST=regression` 还是会在 exfat 的 `setup_prepare` 停住（老问题，与 GDB 无关）；guest 里手动跑。

## 5. 工程经验

1. **GDB 的数据目录不在二进制里**：若只 `cp ${gdb}/bin/gdb` ，guest 里第一次跑会报
   `Python Exception ... gdb._execute_unwinders function is missing`（依据：12/15 guest 实测）。
   原因：`share/gdb`、python 模块在 `${gdb}` 这个 store path 上，而 `writeClosure` 的闭包循环
   会跳过 `all_pkgs` 里的包；补 `cp -r ${gdb} $out/nix/store/` 后不再报。
   `gdb --version` 不受影响，但带 python 的 gdb 需要这些文件。
2. **GDB 源码路径**：不处理时 `break bump` 显示 `file /nix/store/...-demo.c`；
   加 `-fdebug-prefix-map=$PWD=.` 后显示 `file ./demo.c`（依据：12/15 guest 的 `break bump` 输出）。
3. **体积**：无 gdb 的 initramfs 101982 扇区；加默认 gdb + demo 后 166134 扇区；再加 strace 166742 扇区（2KB/扇区）。
   依据：三次构建输出 `ISO image produced: ... sectors`。

## 6. 还没做

- 交互式 `gdb -q -p <PID>` 已经通过（12/15 15:2x），但还没录屏；
- GDB 的 `run` 路径（PTRACE_TRACEME/exec）已经通过；
- strace 已经合进来（`strace -V` 和一次 `strace -p` 通过）；更细的 strace 功能是 M5；
- kselftest 是 M6。
