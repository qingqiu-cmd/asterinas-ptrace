# ptrace 状态机沙盒

一个单文件网页，练 P1 的 `ATTACH / WAIT / CONT / DETACH` 状态迁移。
不依赖任何库，双击就能开。

## 怎么打开

WSL 里最简单：

```bash
explorer.exe docs/team/sandbox/
```

双击 `ptrace-state-machine.html`，用浏览器打开。

或者起一个本地静态服务器：

```bash
cd docs/team/sandbox
python3 -m http.server 8000
# 浏览器打开 http://localhost:8000/ptrace-state-machine.html
```

## 你要做什么

1. 在左侧文本框里实现 `transition(state, action)`；
2. 点 **运行测试**，让 11 个用例全绿；
3. 右侧 **手动玩** 可以点按钮看状态变化；
4. 卡住看右上角 **规则提示**。

## 它和内核的对应

| 沙盒 | 内核 |
|---|---|
| `phase: attached` | tracer 已建立，tracee 在跑 |
| `phase: stopped` | `is_stopped == true`，`state.signal` 有值 |
| `error: EPERM` | `set_tracer` 返回 EPERM（已经有人 trace） |
| `error: ESRCH` | `check_ptrace_stopped` 返回 ESRCH（没停） |
| `error: ECHILD` | wait 找不到可等的子进程 |

做完这个，再去看 `kernel/core/src/process/posix_thread/ptrace/mod.rs` 的
`TraceeStatus`，你会发现就是同一张表。

<details>
<summary>参考答案（先自己写，卡住再点）</summary>

```js
function transition(state, action) {
  const s = { ...state };

  switch (action) {
    case 'ATTACH':
      if (s.phase === 'idle') return { state: { ...s, phase: 'attached' }, error: null };
      if (s.phase === 'exited') return { state: s, error: 'ESRCH' };
      return { state: s, error: 'EPERM' };

    case 'WAIT':
      if (s.phase === 'attached') {
        return { state: { ...s, phase: 'stopped', stop: 'SIGSTOP' }, error: null };
      }
      return { state: s, error: 'ECHILD' };

    case 'CONT':
      if (s.phase !== 'stopped') return { state: s, error: 'ESRCH' };
      return { state: { ...s, phase: 'attached', stop: null, singleStep: false, syscallTrace: false }, error: null };

    case 'SINGLESTEP':
      if (s.phase !== 'stopped') return { state: s, error: 'ESRCH' };
      return { state: { ...s, phase: 'attached', stop: null, singleStep: true }, error: null };

    case 'SYSCALL':
      if (s.phase !== 'stopped') return { state: s, error: 'ESRCH' };
      return { state: { ...s, phase: 'attached', stop: null, syscallTrace: true }, error: null };

    case 'DETACH':
      if (s.phase !== 'stopped') return { state: s, error: 'ESRCH' };
      return { state: { ...s, phase: 'idle', stop: null, singleStep: false, syscallTrace: false }, error: null };

    case 'KILL':
      if (s.phase === 'attached' || s.phase === 'stopped') {
        return { state: { ...s, phase: 'exited', stop: null }, error: null };
      }
      return { state: s, error: 'ESRCH' };

    case 'EXIT':
      return { state: { ...s, phase: 'exited', stop: null }, error: null };

    default:
      return { state: s, error: 'EINVAL' };
  }
}
```

</details>
