//! Known-answer and behaviour tests of the diag-l0 core through its public API only (kept outside `src/` so the
//! skeleton line count measures shipped code, as the C column does).

use xkq_core::{L0, MAX_ADVANCE, QUEUE_CAP, QueueResult, Refusal, validate};

fn content() -> [u8; 32] {
    let mut c = [0u8; 32];
    c[..8].copy_from_slice(&[0x58, 0x4B, 0x51, 0x4C, 0x30, 0x00, 0x00, 0x00]); // content magic
    c[8] = 1;
    c[9] = 1;
    c[10] = 4; // ticks_per_frame
    c[12] = 32; // video_w
    c[14] = 16; // video_h
    c[16] = 32; // video_h_tall
    c[18] = 0x40; // audio_rate 8000 = 0x1F40
    c[19] = 0x1F;
    c[20] = 0x90; // audio_num 400 = 0x0190
    c[21] = 0x01;
    c[22] = 3; // audio_den
    c[24] = 0x00; // amplitude 4096 = 0x1000
    c[25] = 0x10;
    c[26] = 4; // base_half_period
    c
}

fn zeroed() -> L0 {
    // The all-zero state, spelled out field by field (the core never builds a state by value outside tests).
    L0 {
        ticks: 0,
        frames: 0,
        events_applied: 0,
        latch_xor: 0,
        scratch_lo: 0,
        scratch_hi: 0,
        audio_total: 0,
        phase: 0,
        adv_first_frame: 0,
        adv_phase0: 0,
        q_at: [0; QUEUE_CAP as usize],
        q_state: [0; QUEUE_CAP as usize],
        q_head: 0,
        q_count: 0,
        latch: 0,
        loaded: 0,
        advanced: 0,
        last_units: 0,
        adv_frames: 0,
        adv_samples: 0,
        adv_latch: [0; MAX_ADVANCE as usize],
        ticks_per_frame: 0,
        video_w: 0,
        video_h: 0,
        video_h_tall: 0,
        audio_rate: 0,
        audio_num: 0,
        audio_den: 0,
        amplitude: 0,
        base_half_period: 0,
    }
}

#[test]
fn splitmix64_check_value_from_the_spec() {
    // fixtures/l0/diag-l0.spec [power-on]: seed 0 gives 0xE220A8397B1DCDAF then 0x6E789E6AA1B965F4.
    let mut s = zeroed();
    s.power_on(&content(), 0);
    assert_eq!(s.scratch_lo, 0xE220_A839_7B1D_CDAF);
    assert_eq!(s.scratch_hi, 0x6E78_9E6A_A1B9_65F4);
    assert_eq!(s.loaded, 1);
}

#[test]
fn refusals_follow_the_spec_order() {
    assert_eq!(validate(&content()), None);
    assert_eq!(validate(&[0u8; 31]), Some(Refusal::ContentSize));
    let mut c = content();
    c[0] = 0;
    assert_eq!(validate(&c), Some(Refusal::ContentMagic));
    let mut c = content();
    c[8] = 2;
    assert_eq!(validate(&c), Some(Refusal::ContentVersion));
    let mut c = content();
    c[9] = 2;
    assert_eq!(validate(&c), Some(Refusal::ContentKind));
    let mut c = content();
    c[28] = 1;
    assert_eq!(validate(&c), Some(Refusal::ContentReserved));
    let mut c = content();
    c[10] = 17;
    assert_eq!(validate(&c), Some(Refusal::ContentParam));
    let mut c = content();
    c[26] = 0;
    assert_eq!(validate(&c), Some(Refusal::ContentParam));
    assert_eq!(Refusal::ContentParam.id(), "content.param");
    assert_eq!(Refusal::ContentSize.id(), "content.size");
}

#[test]
fn frames_and_audio_counts_for_the_toy_machine() {
    let mut s = zeroed();
    s.power_on(&content(), 7);
    s.advance(12); // 3 frames of 4 ticks: 133 + 133 + 134 samples
    assert_eq!((s.ticks, s.frames), (12, 3));
    assert_eq!(s.audio_samples(), 400);
    assert_eq!(s.video_ready(), 1);
    assert_eq!((s.video_width(), s.video_height()), (32, 16));
}

#[test]
fn input_is_applied_at_its_tick_and_tall_frames_follow_latch_bit_7() {
    let mut s = zeroed();
    s.power_on(&content(), 1);
    assert_eq!(s.queue_input(0, 0x80, 2), QueueResult::Ok);
    assert_eq!(s.queue_input(0, 1, 2), QueueResult::BadArg); // not strictly after
    assert_eq!(s.queue_input(1, 1, 9), QueueResult::BadArg); // port
    s.advance(4);
    assert_eq!(s.events_applied, 1);
    assert_eq!(s.video_height(), 32);
    // ticks 0 and 1 run with latch 0; the event lands at tick 2 (xor 0x80), tick 3 gives rotl(0x80) ^ 0x80
    assert_eq!(s.latch_xor, 0x180);
}

#[test]
fn queue_full_is_reported_after_sixteen_events() {
    let mut s = zeroed();
    s.power_on(&content(), 1);
    let mut at = 0;
    while at < 16 {
        assert_eq!(s.queue_input(0, 1, at), QueueResult::Ok);
        at += 1;
    }
    assert_eq!(s.queue_input(0, 1, 16), QueueResult::QueueFull);
}

#[test]
fn unloaded_advance_changes_nothing_and_does_not_panic() {
    let mut s = zeroed();
    s.init();
    s.advance(10);
    assert_eq!((s.ticks, s.frames, s.advanced), (0, 0, 0));
}
