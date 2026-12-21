use ptrace_rs::{DebugSession, Detached};

fn use_detached(session: DebugSession<Detached>) {
    let _ = session.read_regs();
}

fn main() {}
