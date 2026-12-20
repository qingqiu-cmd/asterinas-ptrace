//! Type-state prototype for ptrace debugging sessions.
//!
//! This crate uses the typestate pattern to encode the debug session state
//! in the type system. Invalid transitions (e.g. reading registers after
//! detach) fail at compile time. The ptrace syscalls themselves are not
//! implemented yet; see `docs/team/experiments/ptrace_rs.md` for the current
//! boundary.

use std::marker::PhantomData;

/// Marker types for session states.
pub struct Attached;
pub struct Waiting;
pub struct Detached;

/// A debug session bound to a tracee PID.
///
/// The state parameter `S` encodes what operations are legal.
pub struct DebugSession<S> {
    pid: i32,
    _state: PhantomData<S>,
}

/// Minimal x86-64 user register set placeholder (27 regs).
pub type UserRegs = [u64; 27];

impl DebugSession<Attached> {
    /// Attach to a running process.
    pub fn attach(pid: i32) -> Result<Self, std::io::Error> {
        // In a real implementation this would call ptrace(PTRACE_ATTACH, pid, ...).
        // For this A-lite experiment we just construct the session.
        Ok(Self {
            pid,
            _state: PhantomData,
        })
    }

    /// Wait for the tracee to stop after attach.
    pub fn wait(self) -> Result<DebugSession<Waiting>, std::io::Error> {
        Ok(DebugSession {
            pid: self.pid,
            _state: PhantomData,
        })
    }

    pub fn pid(&self) -> i32 {
        self.pid
    }
}

impl DebugSession<Waiting> {
    /// Read general-purpose registers while the tracee is stopped.
    pub fn read_regs(&self) -> Result<UserRegs, std::io::Error> {
        Ok([0u64; 27])
    }

    /// Detach from the tracee, consuming the session.
    pub fn detach(self) -> Result<DebugSession<Detached>, std::io::Error> {
        Ok(DebugSession {
            pid: self.pid,
            _state: PhantomData,
        })
    }

    pub fn pid(&self) -> i32 {
        self.pid
    }
}

impl DebugSession<Detached> {
    pub fn pid(&self) -> i32 {
        self.pid
    }

    /// ```compile_fail
    /// use ptrace_rs::{DebugSession, Attached};
    /// fn bad() {
    ///     let s: DebugSession<Attached> = DebugSession::attach(1).unwrap();
    ///     // read_regs is only available in Waiting state
    ///     let _ = s.read_regs();
    /// }
    /// ```
    pub fn _doctest_attach_cannot_read_regs() {}

    /// ```compile_fail
    /// use ptrace_rs::{DebugSession, Detached};
    /// fn bad(s: DebugSession<Detached>) {
    ///     // Detached has no read_regs
    ///     let _ = s.read_regs();
    /// }
    /// ```
    pub fn _doctest_detached_cannot_read_regs() {}
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn positive_attach_wait_read_detach() {
        let s = DebugSession::attach(1234).unwrap();
        assert_eq!(s.pid(), 1234);

        let w = s.wait().unwrap();
        assert_eq!(w.pid(), 1234);
        let regs = w.read_regs().unwrap();
        assert_eq!(regs.len(), 27);

        let d = w.detach().unwrap();
        assert_eq!(d.pid(), 1234);
    }
}
