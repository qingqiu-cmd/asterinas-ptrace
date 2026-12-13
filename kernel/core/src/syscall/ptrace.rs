// SPDX-License-Identifier: MPL-2.0

use ostd::mm::VmIo;

use super::SyscallReturn;
#[cfg(target_arch = "x86_64")]
use crate::arch::ptrace as arch_ptrace;
use crate::{
    prelude::*,
    process::{
        posix_thread::{
            AsPosixThread,
            alien_access::AlienAccessMode,
            ptrace::{PtraceContRequest, PtraceOptions},
        },
        signal::{constants::SIGKILL, sig_num::SigNum, signals::user::UserSignal},
    },
    thread::{Thread, Tid},
};

pub(super) fn sys_ptrace(
    request: u32,
    tid: Tid,
    addr: usize,
    data: usize,
    ctx: &Context,
) -> Result<SyscallReturn> {
    let request = PtraceRequest::try_from(request)
        .map_err(|_| Error::with_message(Errno::EIO, "invalid ptrace request"))?;
    debug!(
        "ptrace: request = {:?}, tid = {}, addr = 0x{:x}, data = 0x{:x}",
        request, tid, addr, data
    );

    match request {
        PtraceRequest::PTRACE_TRACEME => {
            let current_thread = current_thread!();
            let parent_guard = ctx.process.parent().lock();
            let parent_main_thread = parent_guard.process().upgrade().unwrap().main_thread();

            do_ptrace_attach(&parent_main_thread, current_thread)?;
        }
        PtraceRequest::PTRACE_PEEKTEXT | PtraceRequest::PTRACE_PEEKDATA => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            let val = tracee.ptrace_peek_data(addr)?;
            ctx.user_space().write_val(data, &val)?;
        }
        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_PEEKUSER => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            let val = tracee.ptrace_peek_user(addr)?;
            ctx.user_space().write_val(data, &val)?;
        }
        PtraceRequest::PTRACE_POKETEXT | PtraceRequest::PTRACE_POKEDATA => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.ptrace_poke_data(addr, data)?;
        }
        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_POKEUSER => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.ptrace_poke_user(addr, data)?;
        }
        PtraceRequest::PTRACE_CONT => {
            let sig_num = parse_ptrace_injected_signal(data)?;

            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.ptrace_continue(PtraceContRequest::Continue(sig_num), ctx)?;
        }
        PtraceRequest::PTRACE_KILL => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.enqueue_signal(Box::new(UserSignal::new_kill(SIGKILL, ctx)));
        }
        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_SINGLESTEP => {
            let sig_num = parse_ptrace_injected_signal(data)?;

            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.ptrace_continue(PtraceContRequest::SingleStep(sig_num), ctx)?;
        }
        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_GETREGS => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            let regs = tracee.ptrace_get_regs()?;
            ctx.user_space().write_val(data, &regs)?;
        }
        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_GETREGSET => {
            const NT_PRSTATUS: usize = 1;
            const NT_FPREGSET: usize = 2;
            const NT_X86_XSTATE: usize = 0x202;

            // 👈 修改1：保留原始的 Arc<Thread>，别直接覆盖掉
            let tracee_thread = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee_thread.as_posix_thread().unwrap();

            let iov_base: usize = ctx.user_space().read_val(data)?;
            let iov_len: usize = ctx.user_space().read_val(data + 8)?;

            match addr {
                NT_PRSTATUS => {
                    // === 昨天的逻辑：216 字节通用寄存器 ===
                    if iov_len % 8 != 0 {
                        return_errno_with_message!(Errno::EINVAL, "invalid iov_len alignment");
                    }
                    let effective_len = core::cmp::min(iov_len, 216);
                    let regs = tracee.ptrace_get_regs()?;

                    let mut regs_bytes = [0u8; 216];
                    regs_bytes[0..8].copy_from_slice(&regs.r15.to_ne_bytes());
                    regs_bytes[8..16].copy_from_slice(&regs.r14.to_ne_bytes());
                    regs_bytes[16..24].copy_from_slice(&regs.r13.to_ne_bytes());
                    regs_bytes[24..32].copy_from_slice(&regs.r12.to_ne_bytes());
                    regs_bytes[32..40].copy_from_slice(&regs.rbp.to_ne_bytes());
                    regs_bytes[40..48].copy_from_slice(&regs.rbx.to_ne_bytes());
                    regs_bytes[48..56].copy_from_slice(&regs.r11.to_ne_bytes());
                    regs_bytes[56..64].copy_from_slice(&regs.r10.to_ne_bytes());
                    regs_bytes[64..72].copy_from_slice(&regs.r9.to_ne_bytes());
                    regs_bytes[72..80].copy_from_slice(&regs.r8.to_ne_bytes());
                    regs_bytes[80..88].copy_from_slice(&regs.rax.to_ne_bytes());
                    regs_bytes[88..96].copy_from_slice(&regs.rcx.to_ne_bytes());
                    regs_bytes[96..104].copy_from_slice(&regs.rdx.to_ne_bytes());
                    regs_bytes[104..112].copy_from_slice(&regs.rsi.to_ne_bytes());
                    regs_bytes[112..120].copy_from_slice(&regs.rdi.to_ne_bytes());
                    regs_bytes[120..128].copy_from_slice(&regs.orig_rax.to_ne_bytes());
                    regs_bytes[128..136].copy_from_slice(&regs.rip.to_ne_bytes());
                    regs_bytes[136..144].copy_from_slice(&regs.cs.to_ne_bytes());
                    regs_bytes[144..152].copy_from_slice(&regs.rflags.to_ne_bytes()); // 注意：昨天修正的 rflags
                    regs_bytes[152..160].copy_from_slice(&regs.rsp.to_ne_bytes());
                    regs_bytes[160..168].copy_from_slice(&regs.ss.to_ne_bytes());
                    regs_bytes[168..176].copy_from_slice(&regs.fsbase.to_ne_bytes()); // 注意：昨天修正的 fsbase
                    regs_bytes[176..184].copy_from_slice(&regs.gsbase.to_ne_bytes()); // 注意：昨天修正的 gsbase
                    regs_bytes[184..192].copy_from_slice(&regs.ds.to_ne_bytes());
                    regs_bytes[192..200].copy_from_slice(&regs.es.to_ne_bytes());
                    regs_bytes[200..208].copy_from_slice(&regs.fs.to_ne_bytes());
                    regs_bytes[208..216].copy_from_slice(&regs.gs.to_ne_bytes());

                    ctx.user_space()
                        .write_bytes(iov_base, &regs_bytes[..effective_len])?;
                    ctx.user_space().write_val(data + 8, &effective_len)?;
                }
                NT_FPREGSET | NT_X86_XSTATE => {
                    if iov_len % 8 != 0 {
                        return_errno_with_message!(Errno::EINVAL, "invalid iov_len alignment");
                    }

                    // 直接调接口拿字节，之前的 Task downcast 全都不需要了！
                    let fpu_bytes = tracee.ptrace_get_fpu_bytes()?;

                    let mut available_len = fpu_bytes.len();
                    if addr == NT_FPREGSET && available_len > 512 {
                        available_len = 512;
                    }

                    let effective_len = core::cmp::min(iov_len, available_len);

                    ctx.user_space().write_bytes(iov_base, &fpu_bytes[..effective_len])?;
                    ctx.user_space().write_val(data + 8, &effective_len)?;
                }
                            _ => {
                    return_errno_with_message!(Errno::EINVAL, "unsupported regset type");
                }    
            }
        }
        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_SETREGSET => {
            const NT_PRSTATUS: usize = 1;
            const NT_FPREGSET: usize = 2;
            const NT_X86_XSTATE: usize = 0x202;

            // 1. 获取 tracee
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            // 2. 读 iovec
            let iov_base: usize = ctx.user_space().read_val(data)?;
            let iov_len: usize = ctx.user_space().read_val(data + 8)?;

            match addr {
                NT_PRSTATUS => {
                    // 长度校验
                    if iov_len % 8 != 0 {
                        return_errno_with_message!(Errno::EINVAL, "invalid iov_len alignment");
                    }
                    let effective_len = core::cmp::min(iov_len, 216);

                    // 先获取当前的寄存器快照（作为底本）
                    let mut regs = tracee.ptrace_get_regs()?;

                    // 把用户传来的数据读到一个临时的 [u8; 216] 里
                    let mut user_bytes = [0u8; 216];
                    ctx.user_space()
                        .read_bytes(iov_base, &mut user_bytes[..effective_len])?;

                    // 将用户的数据覆盖到底本上
                    let num_words = effective_len / 8;
                    for i in 0..num_words {
                        let mut word_bytes = [0u8; 8];
                        word_bytes.copy_from_slice(&user_bytes[i * 8..(i + 1) * 8]);
                        let val = usize::from_ne_bytes(word_bytes);

                        match i {
                            0 => regs.r15 = val,
                            1 => regs.r14 = val,
                            2 => regs.r13 = val,
                            3 => regs.r12 = val,
                            4 => regs.rbp = val,
                            5 => regs.rbx = val,
                            6 => regs.r11 = val,
                            7 => regs.r10 = val,
                            8 => regs.r9 = val,
                            9 => regs.r8 = val,
                            10 => regs.rax = val,
                            11 => regs.rcx = val,
                            12 => regs.rdx = val,
                            13 => regs.rsi = val,
                            14 => regs.rdi = val,
                            15 => regs.orig_rax = val,
                            16 => regs.rip = val,
                            17 => regs.cs = val,
                            18 => regs.rflags = val,
                            19 => regs.rsp = val,
                            20 => regs.ss = val,
                            21 => regs.fsbase = val,
                            22 => regs.gsbase = val,
                            23 => regs.ds = val,
                            24 => regs.es = val,
                            25 => regs.fs = val,
                            26 => regs.gs = val,
                            _ => unreachable!(),
                        }
                    }

                    tracee.ptrace_set_regs(regs)?;
                    ctx.user_space().write_val(data + 8, &effective_len)?;
                }
                NT_FPREGSET | NT_X86_XSTATE => {
                    if iov_len % 8 != 0 {
                        return_errno_with_message!(Errno::EINVAL, "invalid iov_len alignment");
                    }

                    let current_fpu = tracee.ptrace_get_fpu_bytes()?;
                    let mut available_len = current_fpu.len();
                    if addr == NT_FPREGSET && available_len > 512 {
                        available_len = 512;
                    }
                    let effective_len = core::cmp::min(iov_len, available_len);

                    let mut user_bytes = vec![0u8; effective_len];
                    ctx.user_space().read_bytes(iov_base, &mut user_bytes)?;

                    tracee.ptrace_set_fpu_bytes(&user_bytes)?;
                    
                    ctx.user_space().write_val(data + 8, &effective_len)?;
                }
                _ => {
                    return_errno_with_message!(Errno::EINVAL, "unsupported regset type");
                }
            }
        }

        #[cfg(target_arch = "x86_64")]
        PtraceRequest::PTRACE_SETREGS => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            let regs = ctx
                .user_space()
                .read_val::<arch_ptrace::CUserRegsStruct>(data)?;
            tracee.ptrace_set_regs(regs)?;
        }
        PtraceRequest::PTRACE_SYSCALL => {
            let sig_num = parse_ptrace_injected_signal(data)?;

            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.ptrace_continue(PtraceContRequest::Syscall(sig_num), ctx)?;
        }
        PtraceRequest::PTRACE_SETOPTIONS => {
            let options = PtraceOptions::from_bits(data)
                .ok_or_else(|| Error::with_message(Errno::EINVAL, "invalid ptrace options"))?;

            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            tracee.ptrace_set_options(options)?;
        }
        PtraceRequest::PTRACE_GETEVENTMSG => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let tracee = tracee.as_posix_thread().unwrap();

            let event = tracee.ptrace_get_event()?;
            let eventmsg = event.map(|event| event.message()).unwrap_or(0);
            ctx.user_space().write_val(data, &eventmsg)?;
        }
        PtraceRequest::PTRACE_GETSIGINFO => {
            let tracee = ctx.posix_thread.get_tracee(tid)?;
            let siginfo = tracee.as_posix_thread().unwrap().ptrace_get_siginfo()?;

            ctx.user_space().write_val(data, &siginfo)?;
        }
    }

    Ok(SyscallReturn::Return(0))
}

fn do_ptrace_attach(tracer_thread: &Arc<Thread>, tracee_thread: Arc<Thread>) -> Result<()> {
    let tracer = tracer_thread.as_posix_thread().unwrap();
    let tracee = tracee_thread.as_posix_thread().unwrap();
    if !Arc::ptr_eq(&tracer.process().main_thread(), tracer_thread) {
        return_errno_with_message!(
            Errno::EOPNOTSUPP,
            "using a non-main thread as a tracer is not supported currently"
        );
    }

    if Weak::ptr_eq(tracer.weak_process(), tracee.weak_process()) {
        return_errno_with_message!(
            Errno::EPERM,
            "tracer and tracee must be in different processes"
        );
    }

    tracee.check_alien_access_from(tracer, AlienAccessMode::ATTACH_WITH_REAL_CREDS)?;

    tracer.attach_to(tracer_thread, tracee_thread)
}

fn parse_ptrace_injected_signal(data: usize) -> Result<Option<SigNum>> {
    if data == 0 {
        return Ok(None);
    }

    let sig_num = u8::try_from(data)
        .map_err(|_| Error::with_message(Errno::EINVAL, "invalid signal number"))?;
    let sig_num = SigNum::try_from(sig_num)?;

    Ok(Some(sig_num))
}

#[repr(u32)]
#[derive(Debug, Clone, Copy, TryFromInt)]
#[expect(non_camel_case_types)]
enum PtraceRequest {
    /// Indicates that this thread should be traced by its parent.
    PTRACE_TRACEME = 0,
    /// Reads a word from the thread's text space at address `addr`.
    PTRACE_PEEKTEXT = 1,
    /// Reads a word from the thread's data space at address `addr`.
    PTRACE_PEEKDATA = 2,
    /// Reads a word from the thread's user area at offset `addr`.
    #[cfg(target_arch = "x86_64")]
    PTRACE_PEEKUSER = 3,
    /// Writes the word `data` to the thread's text space at address `addr`.
    PTRACE_POKETEXT = 4,
    /// Writes the word `data` to the thread's data space at address `addr`.
    PTRACE_POKEDATA = 5,
    /// Writes the word `data` to the thread's user area at offset `addr`.
    #[cfg(target_arch = "x86_64")]
    PTRACE_POKEUSER = 6,
    /// Continues the thread.
    PTRACE_CONT = 7,
    /// Kills the thread.
    PTRACE_KILL = 8,
    /// Single-steps the thread.
    #[cfg(target_arch = "x86_64")]
    PTRACE_SINGLESTEP = 9,
    /// Gets all general-purpose registers used by the thread.
    #[cfg(target_arch = "x86_64")]
    PTRACE_GETREGS = 12,
    /// Sets all general-purpose registers used by the thread.
    #[cfg(target_arch = "x86_64")]
    PTRACE_SETREGS = 13,
    /// Continues and stops at the next entry to or return from syscall.
    PTRACE_SYSCALL = 24,
    /// Sets ptrace options.
    PTRACE_SETOPTIONS = 0x4200,
    /// Gets the message of the last ptrace-event-stop.
    PTRACE_GETEVENTMSG = 0x4201,
    /// Gets the `siginfo` of the last ptrace-stop.
    PTRACE_GETSIGINFO = 0x4202,
    // TODO: Support other operations.
    // /// Gets all floating-point registers used by the thread.
    // PTRACE_GETFPREGS = 14,
    // /// Sets all floating-point registers used by the thread.
    // PTRACE_SETFPREGS = 15,
    // /// Attaches to a thread that is already running.
    // PTRACE_ATTACH = 16,
    // /// Detaches from an attached thread.
    // PTRACE_DETACH = 17,
    // /// Gets all extended floating-point registers used by the thread.
    // PTRACE_GETFPXREGS = 18,
    // /// Sets all extended floating-point registers used by the thread.
    // PTRACE_SETFPXREGS = 19,
    // /// Continues and stops at the next syscall, which will not be executed.
    // PTRACE_SYSEMU = 31,
    // /// Single-steps the thread, and the next syscall will not be executed.
    // PTRACE_SYSEMU_SINGLESTEP = 32,
    // /// Gets register contents.
    #[cfg(target_arch = "x86_64")]
    PTRACE_GETREGSET = 0x4204,
    /// Sets register contents.
    #[cfg(target_arch = "x86_64")]
    PTRACE_SETREGSET = 0x4205,
}
