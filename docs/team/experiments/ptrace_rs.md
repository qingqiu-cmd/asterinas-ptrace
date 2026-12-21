# ptrace-rs: A-lite -> real

## Goal
Typestate ptrace wrapper: Attached -> Waiting -> Detached. Real syscalls.

## Impl
- attach: PTRACE_ATTACH
- wait: waitpid
- read_regs: PTRACE_GETREGS (real regs)
- single_step: PTRACE_SINGLESTEP + waitpid
- continue_: PTRACE_CONT + waitpid
- detach: PTRACE_DETACH, consumes self

## Evidence
$ cargo test -- --nocapture
real pid=4250 rip=0x5796e9a6212d
after step rip=0x5796e9a6212b
1 passed + 2 compile_fail passed

## Notes
trybuild not available; used compile_fail doctests.
