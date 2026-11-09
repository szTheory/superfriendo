//! C ABI facade over `xkq-core` (contract: include/xkq/xkq.h; the C twin is c/facade/facade.c).
//!
//! This crate owns the allocator hooks, argument validation, status mapping and the buffer rules. All unsafe
//! code in the Rust skeleton lives here, one `// SAFETY:` comment per block. It exports exactly the eight
//! header entry points, calls the allocator hooks only inside `xkq_create` (one block) and `xkq_load` (one
//! block for the content copy), and never allocates anywhere else. A panic is process-fatal (`panic = "abort"`):
//! nothing unwinds across `extern "C"`.
#![no_std]
#![allow(non_camel_case_types)]

#[cfg(test)]
extern crate std;

use core::ffi::{c_char, c_void};
use core::mem::{align_of, size_of};
use core::ptr;

use xkq_core::{CONTENT_SIZE, L0, MAX_ADVANCE, QueueResult, Refusal};

// ---- the header's types, mirrored with repr(C) (xkq.h) ----

pub type xkq_status = i32;
pub const XKQ_OK: xkq_status = 0;
pub const XKQ_INVALID_ARGUMENT: xkq_status = 1;
pub const XKQ_UNSUPPORTED: xkq_status = 2;
pub const XKQ_BUFFER_TOO_SMALL: xkq_status = 3;
pub const XKQ_RESOURCE_EXHAUSTED: xkq_status = 4;
pub const XKQ_BAD_STATE: xkq_status = 5;

const XKQ_VIDEO_FORMAT_15BIT_LE: u32 = 1;
const XKQ_AUDIO_FORMAT_S16LE_STEREO: u32 = 1;

type AllocFn = unsafe extern "C" fn(ctx: *mut c_void, bytes: u32) -> *mut c_void;
type FreeFn = unsafe extern "C" fn(ctx: *mut c_void, ptr: *mut c_void, bytes: u32);

#[repr(C)]
#[derive(Clone, Copy)]
pub struct xkq_allocator {
    pub ctx: *mut c_void,
    pub alloc: Option<AllocFn>,
    pub free: Option<FreeFn>,
}

#[repr(C)]
pub struct xkq_progress {
    pub ticks: u64,
    pub frames: u64,
    pub events_applied: u64,
    pub latch_xor: u64,
    pub scratch_lo: u64,
    pub scratch_hi: u64,
    pub audio_samples_total: u64,
    pub time_consumed: u64,
}

#[repr(C)]
pub struct xkq_video_desc {
    pub width: u32,
    pub height: u32,
    pub format: u32,
    pub stride: u32,
    pub field: u32,
    pub reserved: u32,
    pub time_consumed: u64,
}

#[repr(C)]
pub struct xkq_audio_desc {
    pub rate: u32,
    pub channels: u32,
    pub format: u32,
    pub samples: u32,
    pub time_consumed: u64,
}

/// The opaque machine of the header: the caller's allocator, the facade-owned content copy and the core state.
#[repr(C)]
pub struct xkq_machine {
    alloc: xkq_allocator,
    content: *mut u8, // facade-owned copy of the 32 content bytes, or null before the first load
    core: L0,
}

const _: () = assert!(
    align_of::<xkq_machine>() <= 16,
    "machine alignment must be at most 16 (D-07)"
);
const _: () = assert!(
    size_of::<xkq_machine>() <= 0xFFFF_FFFF,
    "machine size must fit the hook's u32"
);

const MACHINE_BYTES: u32 = size_of::<xkq_machine>() as u32;

// ---- static, NUL-terminated strings (never owned, never freed) ----

fn refusal_cstr(r: Refusal) -> *const c_char {
    let s: &'static [u8] = match r {
        Refusal::ContentSize => b"content.size\0",
        Refusal::ContentMagic => b"content.magic\0",
        Refusal::ContentVersion => b"content.version\0",
        Refusal::ContentKind => b"content.kind\0",
        Refusal::ContentReserved => b"content.reserved\0",
        Refusal::ContentParam => b"content.param\0",
    };
    s.as_ptr() as *const c_char
}

const PROFILE_UNSUPPORTED: &[u8] = b"profile.unsupported\0";

// ---- helpers ----

/// Calls the allocation hook; a misaligned result counts as an allocation failure.
///
/// # Safety
/// `a` must hold non-null hooks that honour the header's allocator contract.
unsafe fn hook_alloc(a: &xkq_allocator, bytes: u32) -> *mut c_void {
    let (Some(alloc), Some(free)) = (a.alloc, a.free) else {
        return ptr::null_mut();
    };
    // SAFETY: the caller guarantees the hooks are valid per the header; they receive the caller's own ctx.
    let p = unsafe { alloc(a.ctx, bytes) };
    if !p.is_null() && (p as usize) & 15 != 0 {
        // SAFETY: `p` came from this allocator with exactly `bytes`.
        unsafe { free(a.ctx, p, bytes) };
        return ptr::null_mut();
    }
    p
}

/// # Safety
/// `p` must be a valid NUL-terminated C string.
unsafe fn is_diag_l0(p: *const c_char) -> bool {
    let want = b"diag-l0\0";
    let mut i = 0;
    loop {
        // SAFETY: the header requires a NUL-terminated string; we stop at the first NUL (or first difference).
        let c = unsafe { *p.add(i) } as u8;
        if c != want[i] {
            return false;
        }
        if c == 0 {
            return true;
        }
        i += 1;
    }
}

/// # Safety
/// `refusal_id` must be null or point at writable storage for one pointer.
unsafe fn set_refusal(refusal_id: *mut *const c_char, v: *const c_char) {
    if !refusal_id.is_null() {
        // SAFETY: non-null and, by the caller's contract, writable.
        unsafe { *refusal_id = v };
    }
}

// ---- entry points ----

/// # Safety
/// Pointers must satisfy the header contract (xkq.h, `xkq_create`).
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_create.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_create(
    profile_id: *const c_char,
    alloc: *const xkq_allocator,
    out: *mut *mut xkq_machine,
    refusal_id: *mut *const c_char,
) -> xkq_status {
    if profile_id.is_null() || alloc.is_null() || out.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `alloc` is non-null; the caller guarantees it points at a valid allocator descriptor.
    let a = unsafe { *alloc };
    if a.alloc.is_none() || a.free.is_none() {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `profile_id` is non-null and NUL-terminated per the header.
    if !unsafe { is_diag_l0(profile_id) } {
        // SAFETY: `refusal_id` is null or writable per the header.
        unsafe { set_refusal(refusal_id, PROFILE_UNSUPPORTED.as_ptr() as *const c_char) };
        return XKQ_UNSUPPORTED;
    }
    // SAFETY: both hooks are non-null (checked above).
    let m = unsafe { hook_alloc(&a, MACHINE_BYTES) } as *mut xkq_machine;
    if m.is_null() {
        return XKQ_RESOURCE_EXHAUSTED;
    }
    #[cfg(not(feature = "poison-probe"))]
    // SAFETY: `m` is a fresh, 16-aligned block of MACHINE_BYTES bytes from the caller's allocator; all-zero is valid.
    unsafe {
        ptr::write_bytes(m as *mut u8, 0, size_of::<xkq_machine>());
    }
    // SAFETY: `m` is a live, aligned block of MACHINE_BYTES bytes; the writes go through raw field pointers so
    // no reference to not-yet-written fields is formed; the core state is then initialised in place by `init`,
    // which writes every field itself (D-37b).
    unsafe {
        ptr::addr_of_mut!((*m).alloc).write(a);
        ptr::addr_of_mut!((*m).content).write(ptr::null_mut());
        (*ptr::addr_of_mut!((*m).core)).init();
        *out = m;
    }
    // SAFETY: `refusal_id` is null or writable per the header.
    unsafe { set_refusal(refusal_id, ptr::null()) };
    XKQ_OK
}

/// # Safety
/// Pointers must satisfy the header contract (xkq.h, `xkq_destroy`).
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_destroy.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_destroy(owned: *mut *mut xkq_machine) -> xkq_status {
    if owned.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `owned` is non-null and readable per the header.
    let m = unsafe { *owned };
    if m.is_null() {
        return XKQ_OK;
    }
    // SAFETY: `m` is a live machine made by xkq_create, so its allocator and content fields are initialised.
    unsafe {
        let a = (*m).alloc;
        let content = (*m).content;
        if let (Some(_), Some(free)) = (a.alloc, a.free) {
            if !content.is_null() {
                free(a.ctx, content as *mut c_void, CONTENT_SIZE);
            }
            free(a.ctx, m as *mut c_void, MACHINE_BYTES);
        }
        *owned = ptr::null_mut();
    }
    XKQ_OK
}

/// # Safety
/// Pointers must satisfy the header contract (xkq.h, `xkq_load`).
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_load.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_load(
    m: *mut xkq_machine,
    bytes: *const u8,
    size: u32,
    seed: u64,
    refusal_id: *mut *const c_char,
) -> xkq_status {
    if m.is_null() || bytes.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    // Validate the borrowed bytes before any allocation. A wrong size is refused without reading them.
    let view: &[u8] = if size == CONTENT_SIZE {
        // SAFETY: `bytes` is non-null and, per the header, valid for `size` (= 32) bytes for this call.
        unsafe { core::slice::from_raw_parts(bytes, CONTENT_SIZE as usize) }
    } else {
        &[]
    };
    if let Some(why) = xkq_core::validate(view) {
        // SAFETY: `refusal_id` is null or writable per the header.
        unsafe { set_refusal(refusal_id, refusal_cstr(why)) };
        return XKQ_UNSUPPORTED;
    }
    // SAFETY: `m` is a live machine; its allocator was validated at create.
    let a = unsafe { (*m).alloc };
    // SAFETY: the hooks are non-null (checked at create).
    let copy = unsafe { hook_alloc(&a, CONTENT_SIZE) } as *mut u8;
    if copy.is_null() {
        return XKQ_RESOURCE_EXHAUSTED;
    }
    // SAFETY: `copy` is a fresh block of 32 bytes; `bytes` has 32 readable bytes (validated above); the regions
    // cannot overlap because `copy` was just allocated. Then swap, free the previous copy, power on.
    unsafe {
        ptr::copy_nonoverlapping(bytes, copy, CONTENT_SIZE as usize);
        let old = (*m).content;
        (*m).content = copy; // swap: nothing before this line is observable
        if !old.is_null()
            && let Some(free) = a.free
        {
            free(a.ctx, old as *mut c_void, CONTENT_SIZE);
        }
        let arr = &*(copy as *const [u8; CONTENT_SIZE as usize]);
        (*ptr::addr_of_mut!((*m).core)).power_on(arr, seed);
    }
    // SAFETY: `refusal_id` is null or writable per the header.
    unsafe { set_refusal(refusal_id, ptr::null()) };
    XKQ_OK
}

/// # Safety
/// `m` must be null or a live machine from `xkq_create`.
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_set_input.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_set_input(
    m: *mut xkq_machine,
    port: u32,
    state: u32,
    at: u64,
) -> xkq_status {
    if m.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `m` is non-null and a live machine per the header.
    let core = unsafe { &mut (*m).core };
    if core.loaded == 0 {
        return XKQ_BAD_STATE;
    }
    match core.queue_input(port, state, at) {
        QueueResult::Ok => XKQ_OK,
        QueueResult::QueueFull => XKQ_RESOURCE_EXHAUSTED,
        QueueResult::BadArg => XKQ_INVALID_ARGUMENT,
    }
}

/// # Safety
/// `m` must be null or a live machine; `out` null or writable.
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_advance.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_advance(
    m: *mut xkq_machine,
    units: u64,
    out: *mut xkq_progress,
) -> xkq_status {
    if m.is_null() || out.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `m` is non-null and a live machine per the header.
    let core = unsafe { &mut (*m).core };
    if core.loaded == 0 {
        return XKQ_BAD_STATE;
    }
    if !(1..=MAX_ADVANCE as u64).contains(&units) {
        return XKQ_INVALID_ARGUMENT;
    }
    core.advance(units as u32);
    // SAFETY: `out` is non-null and writable per the header.
    unsafe {
        *out = xkq_progress {
            ticks: core.ticks,
            frames: core.frames,
            events_applied: core.events_applied,
            latch_xor: core.latch_xor,
            scratch_lo: core.scratch_lo,
            scratch_hi: core.scratch_hi,
            audio_samples_total: core.audio_total,
            time_consumed: core.last_units as u64,
        };
    }
    XKQ_OK
}

/// # Safety
/// Pointers must satisfy the header contract (xkq.h, buffer rules of `xkq_read_video`).
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_read_video.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_read_video(
    m: *const xkq_machine,
    desc: *mut xkq_video_desc,
    buf: *mut u8,
    capacity: u32,
    needed: *mut u32,
) -> xkq_status {
    if m.is_null() || desc.is_null() || needed.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    if buf.is_null() && capacity > 0 {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `m` is non-null and a live machine per the header; only shared access is taken.
    let core = unsafe { &(*m).core };
    if core.video_ready() == 0 {
        return XKQ_BAD_STATE;
    }
    let w = core.video_width();
    let h = core.video_height();
    let need = w.wrapping_mul(h).wrapping_mul(2);
    if !buf.is_null() && capacity < need {
        // SAFETY: `needed` is non-null and writable per the header.
        unsafe { *needed = need };
        return XKQ_BUFFER_TOO_SMALL;
    }
    if !buf.is_null() {
        // SAFETY: `buf` is non-null and `capacity >= need` bytes are writable (checked above).
        let dst = unsafe { core::slice::from_raw_parts_mut(buf, need as usize) };
        core.video_write(dst);
    }
    // SAFETY: `desc` and `needed` are non-null and writable; the descriptor is written whole, so no stale value
    // or padding reaches a hash.
    unsafe {
        *desc = xkq_video_desc {
            width: w,
            height: h,
            format: XKQ_VIDEO_FORMAT_15BIT_LE,
            stride: w.wrapping_mul(2),
            field: 0,
            reserved: 0,
            time_consumed: core.ticks_per_frame as u64,
        };
        *needed = need;
    }
    XKQ_OK
}

/// # Safety
/// Pointers must satisfy the header contract (xkq.h, buffer rules of `xkq_read_audio`).
// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_read_audio.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn xkq_read_audio(
    m: *const xkq_machine,
    desc: *mut xkq_audio_desc,
    buf: *mut u8,
    capacity: u32,
    needed: *mut u32,
) -> xkq_status {
    if m.is_null() || desc.is_null() || needed.is_null() {
        return XKQ_INVALID_ARGUMENT;
    }
    if buf.is_null() && capacity > 0 {
        return XKQ_INVALID_ARGUMENT;
    }
    // SAFETY: `m` is non-null and a live machine per the header; only shared access is taken.
    let core = unsafe { &(*m).core };
    if core.loaded == 0 || core.advanced == 0 {
        return XKQ_BAD_STATE;
    }
    let samples = core.audio_samples();
    let need = samples.wrapping_mul(4);
    if !buf.is_null() && capacity < need {
        // SAFETY: `needed` is non-null and writable per the header.
        unsafe { *needed = need };
        return XKQ_BUFFER_TOO_SMALL;
    }
    if !buf.is_null() {
        // SAFETY: `buf` is non-null and `capacity >= need` bytes are writable (checked above).
        let dst = unsafe { core::slice::from_raw_parts_mut(buf, need as usize) };
        core.audio_write(dst);
    }
    // SAFETY: `desc` and `needed` are non-null and writable; the descriptor is written whole.
    unsafe {
        *desc = xkq_audio_desc {
            rate: core.audio_rate,
            channels: 2,
            format: XKQ_AUDIO_FORMAT_S16LE_STEREO,
            samples,
            time_consumed: core.last_units as u64,
        };
        *needed = need;
    }
    XKQ_OK
}

// SAFETY: the exported name is unique within libxkq.a and matches the header declaration of xkq_status_name.
#[unsafe(no_mangle)]
pub extern "C" fn xkq_status_name(s: xkq_status) -> *const c_char {
    let name: &'static [u8] = match s {
        XKQ_OK => b"OK\0",
        XKQ_INVALID_ARGUMENT => b"INVALID_ARGUMENT\0",
        XKQ_UNSUPPORTED => b"UNSUPPORTED\0",
        XKQ_BUFFER_TOO_SMALL => b"BUFFER_TOO_SMALL\0",
        XKQ_RESOURCE_EXHAUSTED => b"RESOURCE_EXHAUSTED\0",
        XKQ_BAD_STATE => b"BAD_STATE\0",
        _ => b"UNKNOWN\0",
    };
    name.as_ptr() as *const c_char
}

/// Runtime stub, not a header entry point. The precompiled `core` objects were built with unwinding, so any panic path
/// we link (overflow and bounds checks) pulls in an object that references `rust_eh_personality`; with
/// `panic = "abort"` it is never called. Stable Rust has no `eh_personality` lang item for a `no_std` crate, so
/// the symbol is provided here (tracer finding, plan 01-14; recorded in LANGUAGE-DECISION.md).
// SAFETY: the exported name is the runtime symbol the linker asks for; it is unique within libxkq.a, takes no
// arguments, does nothing and is never reached because panics abort.
#[cfg(not(test))]
#[unsafe(export_name = "rust_eh_personality")]
pub extern "C" fn xkq_rust_eh_personality_stub() {}

/// A panic is process-fatal: the C host has no unwinding, so end the process through the C runtime.
#[cfg(not(test))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo) -> ! {
    unsafe extern "C" {
        safe fn abort() -> !;
    }
    abort()
}
