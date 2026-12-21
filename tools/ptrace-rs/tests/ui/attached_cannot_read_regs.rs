use ptrace_rs::DebugSession;

fn main() {
    let session = DebugSession::attach(1).unwrap();
    let _ = session.read_regs();
}
