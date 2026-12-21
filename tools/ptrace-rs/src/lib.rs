//! Type-safe wrapper around Linux ptrace (x86-64).
//!
//! Uses the typestate pattern: `Attached` → `Waiting` → `Detached`,
//! so invalid operations (e.g. reading registers after detach) fail at compile time.
//! The operations issue real x86-64 Linux ptrace requests.

use std::{
    ffi::{c_int, c_long, c_void},
    marker::PhantomData,
};

#[cfg(not(all(target_arch = "x86_64", target_os = "linux")))]
compile_error!("`ptrace-rs` A-lite currently supports x86-64 Linux only.");

// Linux x86-64 ptrace request constants.
const PTRACE_CONT: c_long = 7;
const PTRACE_SINGLESTEP: c_long = 9;
const PTRACE_GETREGS: c_long = 12;
const PTRACE_ATTACH: c_long = 16;
const PTRACE_DETACH: c_long = 17;

// Linux x86-64 signal numbers used by the tests.
#[cfg(test)]
const SIGKILL: c_int = 9;
#[cfg(test)]
const SIGSTOP: c_int = 19;

extern "C" {
    fn ptrace(request: c_long, pid: c_int, addr: *mut c_void, data: *mut c_void) -> c_long;
    fn waitpid(pid: c_int, status: *mut c_int, options: c_int) -> c_int;
}

#[cfg(test)]
extern "C" {
    fn fork() -> c_int;
    fn pipe(fds: *mut c_int) -> c_int;
    fn read(fd: c_int, buf: *mut c_void, count: usize) -> isize;
    fn write(fd: c_int, buf: *const c_void, count: usize) -> isize;
    fn close(fd: c_int) -> c_int;
    fn kill(pid: c_int, sig: c_int) -> c_int;
    fn raise(sig: c_int) -> c_int;
}

/// Marker types for session states.
pub struct Attached;
pub struct Waiting;
pub struct Detached;

/// A debug session bound to a tracee PID.
pub struct DebugSession<S> {
    pid: i32,
    _state: PhantomData<S>,
}

/// x86-64 Linux `struct user_regs_struct` (27 u64 fields in this exact order).
#[repr(C)]
#[derive(Default, Clone, Copy)]
pub struct UserRegs {
    pub r15: u64,
    pub r14: u64,
    pub r13: u64,
    pub r12: u64,
    pub rbp: u64,
    pub rbx: u64,
    pub r11: u64,
    pub r10: u64,
    pub r9: u64,
    pub r8: u64,
    pub rax: u64,
    pub rcx: u64,
    pub rdx: u64,
    pub rsi: u64,
    pub rdi: u64,
    pub orig_rax: u64,
    pub rip: u64,
    pub cs: u64,
    pub eflags: u64,
    pub rsp: u64,
    pub ss: u64,
    pub fs_base: u64,
    pub gs_base: u64,
    pub ds: u64,
    pub es: u64,
    pub fs: u64,
    pub gs: u64,
}

impl<S> DebugSession<S> {
    pub fn pid(&self) -> i32 {
        self.pid
    }
}

/// Wait until the tracee is stopped.
///
/// `waitpid` with options 0 also reports exits and signal-terminated children.
/// Those states cannot support the register/resume operations exposed by
/// this crate, so the helper turns them into an error.
fn wait_until_stopped(pid: i32) -> Result<(), std::io::Error> {
    let mut status: c_int = 0;
    let ret = unsafe { waitpid(pid, &mut status, 0) };
    if ret == -1 {
        return Err(std::io::Error::last_os_error());
    }
    if ret != pid {
        return Err(std::io::Error::other("waitpid returned an unexpected pid"));
    }
    if status & 0x7f != 0x7f {
        return Err(std::io::Error::other("tracee did not stop"));
    }
    Ok(())
}

impl DebugSession<Attached> {
    /// Real `PTRACE_ATTACH`.
    pub fn attach(pid: i32) -> Result<Self, std::io::Error> {
        let ret = unsafe {
            ptrace(
                PTRACE_ATTACH,
                pid,
                std::ptr::null_mut(),
                std::ptr::null_mut(),
            )
        };
        if ret == -1 {
            return Err(std::io::Error::last_os_error());
        }
        Ok(Self {
            pid,
            _state: PhantomData,
        })
    }

    /// Real `waitpid` for the initial SIGSTOP stop.
    pub fn wait(self) -> Result<DebugSession<Waiting>, std::io::Error> {
        wait_until_stopped(self.pid)?;
        Ok(DebugSession {
            pid: self.pid,
            _state: PhantomData,
        })
    }
}

impl DebugSession<Waiting> {
    /// Real `PTRACE_GETREGS`.
    pub fn read_regs(&self) -> Result<UserRegs, std::io::Error> {
        let mut regs = UserRegs::default();
        let ret = unsafe {
            ptrace(
                PTRACE_GETREGS,
                self.pid,
                std::ptr::null_mut(),
                &mut regs as *mut _ as *mut c_void,
            )
        };
        if ret == -1 {
            return Err(std::io::Error::last_os_error());
        }
        Ok(regs)
    }

    fn resume(&self, request: c_long) -> Result<DebugSession<Waiting>, std::io::Error> {
        let ret = unsafe {
            ptrace(
                request,
                self.pid,
                std::ptr::null_mut(),
                std::ptr::null_mut(),
            )
        };
        if ret == -1 {
            return Err(std::io::Error::last_os_error());
        }
        wait_until_stopped(self.pid)?;
        Ok(DebugSession {
            pid: self.pid,
            _state: PhantomData,
        })
    }

    /// Real `PTRACE_SINGLESTEP`, then wait for the next stop.
    pub fn single_step(self) -> Result<DebugSession<Waiting>, std::io::Error> {
        self.resume(PTRACE_SINGLESTEP)
    }

    /// Real `PTRACE_CONT`, then wait for the next stop.
    pub fn continue_(self) -> Result<DebugSession<Waiting>, std::io::Error> {
        self.resume(PTRACE_CONT)
    }

    /// Real `PTRACE_DETACH`, consuming self.
    pub fn detach(self) -> Result<DebugSession<Detached>, std::io::Error> {
        let ret = unsafe {
            ptrace(
                PTRACE_DETACH,
                self.pid,
                std::ptr::null_mut(),
                std::ptr::null_mut(),
            )
        };
        if ret == -1 {
            return Err(std::io::Error::last_os_error());
        }
        Ok(DebugSession {
            pid: self.pid,
            _state: PhantomData,
        })
    }
}

impl DebugSession<Detached> {
    /// ```compile_fail
    /// use ptrace_rs::*;
    /// let s = DebugSession::attach(1).unwrap();
    /// let _ = s.read_regs(); // Attached cannot read_regs
    /// ```
    pub fn _doctest_attached_cannot_read_regs() {}

    /// ```compile_fail
    /// use ptrace_rs::*;
    /// fn f(s: DebugSession<Detached>) { let _ = s.read_regs(); }
    /// ```
    pub fn _doctest_detached_cannot_read_regs() {}
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn real_attach_step_detach() {
        let mut fds = [0 as c_int; 2];
        assert_eq!(unsafe { pipe(fds.as_mut_ptr()) }, 0);

        let pid = unsafe { fork() };
        assert!(pid >= 0, "fork failed");
        if pid == 0 {
            // Child: signal ready, then block on a pipe read.
            unsafe {
                close(fds[0]);
                let b = [1u8; 1];
                write(fds[1], b.as_ptr() as *const c_void, 1);
                let mut buf = [0u8; 1];
                let _ = read(fds[0], buf.as_mut_ptr() as *mut c_void, 1);
                loop {
                    std::hint::spin_loop();
                }
            }
        }
        unsafe { close(fds[1]) };

        // Parent: wait until the child has reached the blocking read.
        let mut buf = [0u8; 1];
        let n = unsafe { read(fds[0], buf.as_mut_ptr() as *mut c_void, 1) };
        assert_eq!(n, 1);

        // Real attach -> wait -> read_regs.
        let s = DebugSession::attach(pid).expect("attach");
        let w = s.wait().expect("wait");
        let regs = w.read_regs().expect("read_regs");
        eprintln!("real pid={} rip={:#x}", pid, regs.rip);
        assert_ne!(regs.rip, 0, "rip should be non-zero, got {}", regs.rip);

        // single_step, then read registers again.
        let w = w.single_step().expect("single_step");
        let regs2 = w.read_regs().expect("read_regs after step");
        eprintln!("after step rip={:#x}", regs2.rip);

        // detach and terminate the child.
        let _d = w.detach().expect("detach");
        unsafe {
            kill(pid, SIGKILL);
        }
        let mut status: c_int = 0;
        unsafe {
            waitpid(pid, &mut status, 0);
        }
    }

    #[test]
    fn real_attach_continue_detach() {
        let mut fds = [0 as c_int; 2];
        assert_eq!(unsafe { pipe(fds.as_mut_ptr()) }, 0);

        let pid = unsafe { fork() };
        assert!(pid >= 0, "fork failed");
        if pid == 0 {
            // Child: signal ready, then repeatedly stop itself.
            unsafe {
                close(fds[0]);
                let b = [1u8; 1];
                write(fds[1], b.as_ptr() as *const c_void, 1);
                loop {
                    raise(SIGSTOP);
                }
            }
        }
        unsafe { close(fds[1]) };

        let mut buf = [0u8; 1];
        let n = unsafe { read(fds[0], buf.as_mut_ptr() as *mut c_void, 1) };
        assert_eq!(n, 1);

        let s = DebugSession::attach(pid).expect("attach");
        let w = s.wait().expect("wait");
        let w = w.continue_().expect("continue");
        let _d = w.detach().expect("detach");

        unsafe {
            kill(pid, SIGKILL);
        }
        let mut status: c_int = 0;
        unsafe {
            waitpid(pid, &mut status, 0);
        }
    }
}
