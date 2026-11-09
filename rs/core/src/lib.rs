//! Host-free core of the original diagnostic toy machine `diag-l0` (not an SNES).
//!
//! Rust skeleton of the same machine as `c/core/l0_core.c` (content layout and tick semantics:
//! `fixtures/l0/diag-l0.spec`). Rules this crate follows (D-07, D-08, D-31, D-37b):
//!  - `no_std`, no `alloc`, no dependencies, no `build.rs`, no unsafe code (`forbid(unsafe_code)`);
//!  - the whole machine is one fixed-size state block the caller provides; all-zero is a valid
//!    (unloaded) state and [`L0::init`] still writes every field itself, in place;
//!  - fixed-width integers only in the state, explicit `wrapping_*` arithmetic wherever the C core wraps
//!    (the build runs with `overflow-checks = true`, so a missed wrap is a stop, not a silent wrap);
//!  - serialisation is field by field, little-endian; no float, no clock, no host callback.
#![cfg_attr(not(test), no_std)]
#![forbid(unsafe_code)]

pub const CONTENT_SIZE: u32 = 32;
pub const QUEUE_CAP: u32 = 16;
pub const MAX_ADVANCE: u32 = 64;
pub const MAX_TPF: u32 = 16;

/// A static refusal id. The facade maps each to its NUL-terminated string.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Refusal {
    ContentSize,
    ContentMagic,
    ContentVersion,
    ContentKind,
    ContentReserved,
    ContentParam,
}

impl Refusal {
    /// The registered refusal id (docs: fixtures/l0/diag-l0.spec, [refusals]).
    pub const fn id(self) -> &'static str {
        match self {
            Refusal::ContentSize => "content.size",
            Refusal::ContentMagic => "content.magic",
            Refusal::ContentVersion => "content.version",
            Refusal::ContentKind => "content.kind",
            Refusal::ContentReserved => "content.reserved",
            Refusal::ContentParam => "content.param",
        }
    }
}

/// Result of [`L0::queue_input`] (the facade maps it to its status codes).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum QueueResult {
    Ok,
    BadArg,
    QueueFull,
}

/// The one fixed-size machine state block. `repr(C)` so its size and layout are stable and all-zero is valid.
#[repr(C)]
pub struct L0 {
    // progress record
    pub ticks: u64,
    pub frames: u64,
    pub events_applied: u64,
    pub latch_xor: u64,
    pub scratch_lo: u64, // power-on derived
    pub scratch_hi: u64, // power-on derived
    pub audio_total: u64,
    pub phase: u64, // square-wave phase in samples, continues across frames
    // last advance (what the read calls describe)
    pub adv_first_frame: u64, // index F of the first frame completed by the last advance
    pub adv_phase0: u64,      // phase before that frame's samples
    // input queue (ring of QUEUE_CAP)
    pub q_at: [u64; QUEUE_CAP as usize],
    pub q_state: [u32; QUEUE_CAP as usize],
    pub q_head: u32,
    pub q_count: u32,
    // machine state
    pub latch: u32, // current input state, 0..0xFFFF
    pub loaded: u32,
    pub advanced: u32, // an advance has completed since the last power-on
    pub last_units: u32,
    pub adv_frames: u32,  // frames completed by the last advance, 0..MAX_ADVANCE
    pub adv_samples: u32, // audio samples produced by the last advance
    pub adv_latch: [u32; MAX_ADVANCE as usize], // latch at the tick that completed each frame
    // content parameters (parsed from the validated 32 bytes at power-on)
    pub ticks_per_frame: u32,
    pub video_w: u32,
    pub video_h: u32,
    pub video_h_tall: u32,
    pub audio_rate: u32,
    pub audio_num: u32,
    pub audio_den: u32,
    pub amplitude: u32,
    pub base_half_period: u32,
}

const _: () = assert!(
    core::mem::align_of::<L0>() <= 16,
    "state alignment must be at most 16 (D-07)"
);

// ---- little-endian helpers (field by field) ----

fn rd16(p: &[u8], off: usize) -> u32 {
    (p[off] as u32) | ((p[off + 1] as u32) << 8)
}

fn rd32(p: &[u8], off: usize) -> u32 {
    (p[off] as u32)
        | ((p[off + 1] as u32) << 8)
        | ((p[off + 2] as u32) << 16)
        | ((p[off + 3] as u32) << 24)
}

const MAGIC: [u8; 8] = [0x58, 0x4B, 0x51, 0x4C, 0x30, 0x00, 0x00, 0x00];

fn dim_ok(d: u32) -> bool {
    d == 16 || d == 32
}

/// Validate borrowed content bytes. `None` if acceptable, else the static refusal (checked in spec order).
pub fn validate(bytes: &[u8]) -> Option<Refusal> {
    if bytes.len() != CONTENT_SIZE as usize {
        return Some(Refusal::ContentSize);
    }
    let mut i = 0;
    while i < 8 {
        if bytes[i] != MAGIC[i] {
            return Some(Refusal::ContentMagic);
        }
        i += 1;
    }
    if bytes[8] != 1 {
        return Some(Refusal::ContentVersion);
    }
    if bytes[9] != 1 {
        return Some(Refusal::ContentKind);
    }
    if rd32(bytes, 28) != 0 {
        return Some(Refusal::ContentReserved);
    }
    let tpf = rd16(bytes, 10);
    let num = rd16(bytes, 20);
    let den = rd16(bytes, 22);
    if tpf == 0 || tpf > MAX_TPF {
        return Some(Refusal::ContentParam);
    }
    if !dim_ok(rd16(bytes, 12)) || !dim_ok(rd16(bytes, 14)) || !dim_ok(rd16(bytes, 16)) {
        return Some(Refusal::ContentParam);
    }
    if den == 0 || num > 400 * den {
        return Some(Refusal::ContentParam);
    }
    // A zero half period would divide by zero; an amplitude above 32767 has no S16 negative.
    if rd16(bytes, 26) == 0 || rd16(bytes, 24) > 32767 {
        return Some(Refusal::ContentParam);
    }
    None
}

// ---- splitmix64 mixing step, written from the published algorithm description ----

const SM_GAMMA: u64 = 0x9E37_79B9_7F4A_7C15;

fn sm_mix(x: u64) -> u64 {
    let mut z = x;
    z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9);
    z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB);
    z ^ (z >> 31)
}

impl L0 {
    /// Write every field of the state (unloaded machine), in place.
    pub fn init(&mut self) {
        self.ticks = 0;
        self.frames = 0;
        self.events_applied = 0;
        self.latch_xor = 0; // poison-probe-field
        self.scratch_lo = 0;
        self.scratch_hi = 0;
        self.audio_total = 0;
        self.phase = 0;
        self.adv_first_frame = 0;
        self.adv_phase0 = 0;
        let mut i = 0;
        while i < QUEUE_CAP as usize {
            self.q_at[i] = 0;
            self.q_state[i] = 0;
            i += 1;
        }
        self.q_head = 0;
        self.q_count = 0;
        self.latch = 0;
        self.loaded = 0;
        self.advanced = 0;
        self.last_units = 0;
        self.adv_frames = 0;
        self.adv_samples = 0;
        let mut j = 0;
        while j < MAX_ADVANCE as usize {
            self.adv_latch[j] = 0;
            j += 1;
        }
        self.ticks_per_frame = 0;
        self.video_w = 0;
        self.video_h = 0;
        self.video_h_tall = 0;
        self.audio_rate = 0;
        self.audio_num = 0;
        self.audio_den = 0;
        self.amplitude = 0;
        self.base_half_period = 0;
    }

    /// Reset the state as [`L0::init`] does, then parse validated content and power on from `seed`
    /// (policy l0-splitmix64-v0). Each state field has exactly one reset write, in `init`.
    pub fn power_on(&mut self, content: &[u8; CONTENT_SIZE as usize], seed: u64) {
        self.init();
        self.ticks_per_frame = rd16(content, 10);
        self.video_w = rd16(content, 12);
        self.video_h = rd16(content, 14);
        self.video_h_tall = rd16(content, 16);
        self.audio_rate = rd16(content, 18);
        self.audio_num = rd16(content, 20);
        self.audio_den = rd16(content, 22);
        self.amplitude = rd16(content, 24);
        self.base_half_period = rd16(content, 26);
        self.scratch_lo = sm_mix(seed.wrapping_add(SM_GAMMA));
        self.scratch_hi = sm_mix(seed.wrapping_add(SM_GAMMA).wrapping_add(SM_GAMMA));
        self.loaded = 1;
    }

    // ---- input ----

    /// Queue an input event.
    pub fn queue_input(&mut self, port: u32, state: u32, at: u64) -> QueueResult {
        if port != 0 || state > 0xFFFF {
            return QueueResult::BadArg;
        }
        if at < self.ticks {
            return QueueResult::BadArg;
        }
        if self.q_count > 0 {
            let last = self.q_head.wrapping_add(self.q_count).wrapping_sub(1) % QUEUE_CAP;
            if at <= self.q_at[last as usize] {
                return QueueResult::BadArg;
            }
        }
        if self.q_count >= QUEUE_CAP {
            return QueueResult::QueueFull;
        }
        let tail = self.q_head.wrapping_add(self.q_count) % QUEUE_CAP;
        self.q_at[tail as usize] = at;
        self.q_state[tail as usize] = state;
        self.q_count = self.q_count.wrapping_add(1);
        QueueResult::Ok
    }

    // ---- audio helpers shared by advance (counts) and audio_write (samples) ----

    /// Samples of frame `f`: floor((f+1)*num/den) - floor(f*num/den) (133, 133, 134 for 400/3).
    fn frame_samples(&self, f: u64) -> u32 {
        let num = self.audio_num as u64;
        let den = self.audio_den as u64;
        let hi = f.wrapping_add(1).wrapping_mul(num) / den;
        let lo = f.wrapping_mul(num) / den;
        hi.wrapping_sub(lo) as u32
    }

    /// Half period in samples: base * (1 + trailing zero bits of the latch); the latch must be non-zero.
    fn half_period(&self, latch: u32) -> u32 {
        self.base_half_period
            .wrapping_mul(1u32.wrapping_add(latch.trailing_zeros()))
    }

    // ---- advance ----

    /// Advance `units` ticks (1..=MAX_ADVANCE, checked by the caller). An unloaded state is left unchanged.
    pub fn advance(&mut self, units: u32) {
        if self.loaded == 0 || self.ticks_per_frame == 0 || self.audio_den == 0 {
            return;
        }
        self.adv_frames = 0;
        self.adv_samples = 0;
        self.last_units = units;
        let mut u = 0;
        while u < units {
            if self.q_count > 0 && self.q_at[self.q_head as usize] == self.ticks {
                self.latch = self.q_state[self.q_head as usize];
                self.q_head = self.q_head.wrapping_add(1) % QUEUE_CAP;
                self.q_count = self.q_count.wrapping_sub(1);
                self.events_applied = self.events_applied.wrapping_add(1);
            }
            self.latch_xor = self.latch_xor.rotate_left(1) ^ (self.latch as u64);
            self.ticks = self.ticks.wrapping_add(1);
            if self.ticks.is_multiple_of(self.ticks_per_frame as u64) {
                let f = self.frames;
                self.frames = self.frames.wrapping_add(1);
                if self.adv_frames == 0 {
                    self.adv_first_frame = f;
                    self.adv_phase0 = self.phase;
                }
                self.adv_latch[self.adv_frames as usize] = self.latch;
                self.adv_frames = self.adv_frames.wrapping_add(1);
                let n = self.frame_samples(f);
                self.adv_samples = self.adv_samples.wrapping_add(n);
                self.audio_total = self.audio_total.wrapping_add(n as u64);
                if self.latch == 0 {
                    self.phase = 0;
                } else {
                    self.phase = self.phase.wrapping_add(n as u64);
                }
            }
            u = u.wrapping_add(1);
        }
        self.advanced = 1;
    }

    // ---- video ----

    /// 1 if the last advance completed a frame, else 0.
    pub fn video_ready(&self) -> u32 {
        if self.loaded != 0 && self.advanced != 0 && self.adv_frames > 0 {
            1
        } else {
            0
        }
    }

    pub fn video_width(&self) -> u32 {
        self.video_w
    }

    /// Height of the last completed frame (the tall height when latch bit 7 was set at that tick).
    pub fn video_height(&self) -> u32 {
        if self.adv_frames == 0 {
            return self.video_h;
        }
        let latch = self.adv_latch[(self.adv_frames - 1) as usize];
        if (latch & 0x80) != 0 {
            self.video_h_tall
        } else {
            self.video_h
        }
    }

    /// Writes width*height*2 bytes (15-bit pixels, little-endian) into `dst` (which must be at least that long).
    pub fn video_write(&self, dst: &mut [u8]) {
        if self.adv_frames == 0 {
            return;
        }
        let latch = self.adv_latch[(self.adv_frames - 1) as usize];
        let w = self.video_w;
        let h = self.video_height();
        let cw = w / 4;
        let ch = h / 4;
        let mut o: usize = 0;
        let mut y = 0;
        while y < h {
            let mut x = 0;
            while x < w {
                let cell = (y / ch).wrapping_mul(4).wrapping_add(x / cw);
                if ((latch >> cell) & 1) != 0 {
                    dst[o] = 0xFF;
                    dst[o + 1] = 0x7F;
                } else {
                    dst[o] = 0x00;
                    dst[o + 1] = 0x00;
                }
                o += 2;
                x += 1;
            }
            y += 1;
        }
    }

    // ---- audio ----

    /// Audio samples produced by the last advance.
    pub fn audio_samples(&self) -> u32 {
        self.adv_samples
    }

    /// Writes audio_samples*4 bytes into `dst`: S16 little-endian, L then R.
    pub fn audio_write(&self, dst: &mut [u8]) {
        let mut phase = self.adv_phase0;
        let mut o: usize = 0;
        let mut j = 0;
        while j < self.adv_frames {
            let n = self.frame_samples(self.adv_first_frame.wrapping_add(j as u64));
            let latch = self.adv_latch[j as usize];
            if latch == 0 {
                let mut k = 0;
                while k < n {
                    dst[o] = 0;
                    dst[o + 1] = 0;
                    dst[o + 2] = 0;
                    dst[o + 3] = 0;
                    o += 4;
                    k += 1;
                }
                phase = 0;
            } else {
                let half = self.half_period(latch) as u64;
                let mut k = 0;
                while k < n {
                    // even half-periods are +amplitude, odd ones -amplitude (two's complement S16)
                    let v = if ((phase / half) & 1) == 0 {
                        self.amplitude
                    } else {
                        0x10000u32.wrapping_sub(self.amplitude) & 0xFFFF
                    };
                    dst[o] = (v & 0xFF) as u8;
                    dst[o + 1] = ((v >> 8) & 0xFF) as u8;
                    dst[o + 2] = dst[o];
                    dst[o + 3] = dst[o + 1];
                    o += 4;
                    phase = phase.wrapping_add(1);
                    k += 1;
                }
            }
            j += 1;
        }
    }
}
