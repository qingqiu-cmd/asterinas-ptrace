// P1 状态机练习（沙盒 11/11 的版本，已整理格式）
//
// 对应内核：
//   idle      -> 没有 tracer
//   attached  -> tracer 已建立，tracee 在跑
//   stopped   -> is_stopped == true，state.signal 有值
//   exited    -> 线程退出
//
// 注意：沙盒里的 WAIT 是“同步”的（attached 立刻变 stopped）。
// 内核里不是：SIGSTOP 先让 tracee 停，wait 只是读状态。见 P1_GUIDE §10。

function transition(state, action) {
  switch (action) {
    case 'ATTACH':
      if (state.phase === 'idle') {
        return { state: { ...state, phase: 'attached' }, error: null };
      }
      if (state.phase === 'exited') {
        return { state, error: 'ESRCH' };
      }
      return { state, error: 'EPERM' };

    case 'WAIT':
      if (state.phase === 'attached') {
        return {
          state: { ...state, phase: 'stopped', stop: 'SIGSTOP' },
          error: null,
        };
      }
      return { state, error: 'ECHILD' };

    case 'CONT':
      if (state.phase !== 'stopped') {
        return { state, error: 'ESRCH' };
      }
      return {
        state: {
          ...state,
          phase: 'attached',
          stop: null,
          singleStep: false,
          syscallTrace: false,
        },
        error: null,
      };

    case 'SINGLESTEP':
      if (state.phase !== 'stopped') {
        return { state, error: 'ESRCH' };
      }
      return {
        state: {
          ...state,
          phase: 'attached',
          stop: null,
          singleStep: true,
          syscallTrace: false,
        },
        error: null,
      };

    case 'SYSCALL':
      if (state.phase !== 'stopped') {
        return { state, error: 'ESRCH' };
      }
      return {
        state: {
          ...state,
          phase: 'attached',
          stop: null,
          singleStep: false,
          syscallTrace: true,
        },
        error: null,
      };

    case 'DETACH':
      if (state.phase !== 'stopped') {
        return { state, error: 'ESRCH' };
      }
      return {
        state: {
          ...state,
          phase: 'idle',
          stop: null,
          singleStep: false,
          syscallTrace: false,
        },
        error: null,
      };

    case 'KILL':
      if (state.phase === 'attached' || state.phase === 'stopped') {
        return {
          state: {
            ...state,
            phase: 'exited',
            stop: null,
            singleStep: false,
            syscallTrace: false,
          },
          error: null,
        };
      }
      return { state, error: 'ESRCH' };

    case 'EXIT':
      return {
        state: {
          ...state,
          phase: 'exited',
          stop: null,
          singleStep: false,
          syscallTrace: false,
        },
        error: null,
      };

    default:
      return { state, error: 'EINVAL' };
  }
}
