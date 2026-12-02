/*
 * snap.inc - the S0 snapshot (plan 11-01, format xkq-save-v1): CRC-32C, the snapshot writer, xkq_core_sys_read_state
 * (the exact inverse of xkq_core_sys_write_state) and the staged restore. Included from sys.c as its LAST part so every
 * static helper above is visible; it is part of the unity core, so core-purity, the wasm object and the mutants see it.
 *
 * Layout and exclusion list: see the comment above XKQ_SNAPSHOT_VERSION in sys.h. Rules of this file: no libc, no local
 * arrays (the wasm object keeps no stack), no aggregate copies (loops), tables static const, every exported name xkq_core_*.
 * Refusal ids are static strings. The restore check order is size, trailer CRC, header fields, payload validation, commit.
 *
 * Payload offsets used by the validate pass (derived by hand from the write order, re-checked by the snap.layout-sum case
 * against consumer/state_layout.h): the system block is 224 bytes (clock block 56, CPU 80, bus words 64, probe 24) followed by
 * WRAM, so the S0 extension starts at XKQ_SYS_STATE_BYTES (131296).
 */

#define SNAP_CPU_AT 56u
#define SNAP_FLAT_AT 136u
#define SNAP_PAD0_AT 168u
#define SNAP_PAD1_AT 172u
#define SNAP_EXT_AT XKQ_SYS_STATE_BYTES
/* offsets inside the extension: enabled word 0; input reserved words 328..347; DMA reserved words 181572..181579;
 * audio reserved word 181648; PPU2 reserved words (the 175-word PPU2 block starts at 181668, reserved at +688);
 * HDMA reserved words (+736) */
#define SNAP_EXT_INPUT_RESERVED_AT (SNAP_EXT_AT + 328u)
#define SNAP_EXT_DMA_RESERVED_AT (SNAP_EXT_AT + 181572u)
#define SNAP_EXT_AUDIO_RESERVED_AT (SNAP_EXT_AT + 181648u)
#define SNAP_EXT_PPU2_RESERVED_AT (SNAP_EXT_AT + 181668u + 688u)
#define SNAP_EXT_HDMA_RESERVED_AT (SNAP_EXT_AT + 181668u + 736u)

/* header field offsets */
#define SNAP_H_VERSION 4u
#define SNAP_H_ZERO 5u
#define SNAP_H_HEADER_LEN 8u
#define SNAP_H_PROFILE 12u
#define SNAP_H_CONTENT_SIZE 36u
#define SNAP_H_CONTENT_CRC 40u
#define SNAP_H_ADVANCED 44u
#define SNAP_H_LAST_AUDIO 48u
#define SNAP_H_LAST_DELTA 52u
#define SNAP_H_PAYLOAD_LEN 60u

static const uint8_t k_snap_magic[4] = {0x58u, 0x4Bu, 0x51u, 0x53u};
static const uint8_t k_snap_profile[XKQ_SNAPSHOT_PROFILE_BYTES] = {
    's', '0', '-', 'n', 't', 's', 'c', '-', 'l', 'o', 'r', 'o', 'm', 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};

uint32_t xkq_core_crc32c(const uint8_t *bytes, uint32_t count) {
  uint32_t crc = 0xFFFFFFFFu;
  uint32_t i;
  uint32_t k;
  for (i = 0u; i < count; i++) {
    crc ^= (uint32_t)bytes[i];
    for (k = 0u; k < 8u; k++) crc = (crc >> 1) ^ (0x82F63B78u & (0u - (crc & 1u)));
  }
  return ~crc;
}

static uint32_t snap_get32(const uint8_t *src, uint32_t at) {
  return (uint32_t)src[at] | ((uint32_t)src[at + 1u] << 8) | ((uint32_t)src[at + 2u] << 16) |
         ((uint32_t)src[at + 3u] << 24);
}

static uint64_t snap_get64(const uint8_t *src, uint32_t at) {
  uint64_t v = 0u;
  uint32_t i;
  for (i = 0u; i < 8u; i++) v |= (uint64_t)src[at + i] << (8u * i);
  return v;
}

static uint32_t snap_get16(const uint8_t *src, uint32_t at) {
  return (uint32_t)src[at] | ((uint32_t)src[at + 1u] << 8);
}

/* Copies n bytes and returns the offset after them. */
static uint32_t snap_get_bytes(uint8_t *dst, const uint8_t *src, uint32_t at, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) dst[i] = src[at + i];
  return at + n;
}

/* 1 when the n bytes at `at` are all zero. */
static uint32_t snap_zero_bytes(const uint8_t *src, uint32_t at, uint32_t n) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    if (src[at + i] != 0u) return 0u;
  }
  return 1u;
}

/* ---- validate pass: reads the buffer, assigns nothing ---- */
static const char *snap_payload_check(const uint8_t *src) {
  if (snap_zero_bytes(src, SNAP_EXT_AT + 1u, 3u) == 0u) return "snapshot.reserved";
  if (cpu_state_ranges_ok(src + SNAP_CPU_AT) == 0u) return "snapshot.field";
  if (snap_get32(src, SNAP_CPU_AT + 52u) != XKQ_FAULT_NONE) return "snapshot.fault";
  if (snap_get32(src, SNAP_CPU_AT + 48u) != 0u) return "snapshot.field";
  if (snap_get32(src, SNAP_FLAT_AT) != 0u) return "snapshot.field";
  if (snap_get32(src, SNAP_PAD0_AT) != 0u && snap_get32(src, SNAP_PAD0_AT) != 4u) return "snapshot.field";
  if (src[SNAP_EXT_AT] != 1u) return "snapshot.field";
  if (snap_zero_bytes(src, SNAP_PAD1_AT, 28u) == 0u || snap_zero_bytes(src, SNAP_EXT_INPUT_RESERVED_AT, 20u) == 0u ||
      snap_zero_bytes(src, SNAP_EXT_DMA_RESERVED_AT, 8u) == 0u ||
      snap_zero_bytes(src, SNAP_EXT_AUDIO_RESERVED_AT, 4u) == 0u ||
      snap_zero_bytes(src, SNAP_EXT_PPU2_RESERVED_AT, 12u) == 0u ||
      snap_zero_bytes(src, SNAP_EXT_HDMA_RESERVED_AT, 12u) == 0u) return "snapshot.reserved";
  return (const char *)0;
}

/* ---- commit pass: every serialized field on its own line, in write order; then the excluded-field resets ---- */
static void snap_commit(xkq_core_sys *s, const uint8_t *src) {
  uint32_t at = 0u;
  uint32_t i;
  uint32_t j;
  xkq_core_spc700 *c = &s->snes_spc;
  xkq_core_dsp *d = &s->snes_dsp;
  s->clock = snap_get64(src, at); at += 8u;
  s->accesses = snap_get64(src, at); at += 8u;
  s->hold_until = snap_get64(src, at); at += 8u;
  s->stall_total = snap_get64(src, at); at += 8u;
  s->inj_ordinal = snap_get64(src, at); at += 8u;
  s->inj_len = snap_get64(src, at); at += 8u;
  s->phase0 = snap_get64(src, at); at += 8u;
  s->c = snap_get32(src, at); at += 4u;
  s->x = snap_get32(src, at); at += 4u;
  s->y = snap_get32(src, at); at += 4u;
  s->s = snap_get32(src, at); at += 4u;
  s->d = snap_get32(src, at); at += 4u;
  s->pc = snap_get32(src, at); at += 4u;
  s->dbr = snap_get32(src, at); at += 4u;
  s->pbr = snap_get32(src, at); at += 4u;
  s->p = snap_get32(src, at); at += 4u;
  s->e = snap_get32(src, at); at += 4u;
  s->halt = snap_get32(src, at); at += 4u;
  s->pend = snap_get32(src, at); at += 4u;
  s->pins_emx = snap_get32(src, at); at += 4u;
  s->fault = snap_get32(src, at); at += 4u;
  s->poll_clock = snap_get64(src, at); at += 8u;
  s->nmi_edge_at = snap_get64(src, at); at += 8u;
  s->irq_assert_at = snap_get64(src, at); at += 8u;
  s->flat_mode = snap_get32(src, at); at += 4u;
  s->flat_bytes = snap_get32(src, at); at += 4u;
  s->memsel = snap_get32(src, at); at += 4u;
  s->hold_owner = snap_get32(src, at); at += 4u;
  s->latch_cpu = snap_get32(src, at); at += 4u;
  s->latch_ppu1 = snap_get32(src, at); at += 4u;
  s->latch_ppu2 = snap_get32(src, at); at += 4u;
  s->latch_cpuint = snap_get32(src, at); at += 4u;
  s->pad0 = snap_get32(src, at); at += 4u;
  s->pad1 = snap_get32(src, at); at += 4u;
  s->pad2 = snap_get32(src, at); at += 4u;
  s->pad3 = snap_get32(src, at); at += 4u;
  s->pad4 = snap_get32(src, at); at += 4u;
  s->pad5 = snap_get32(src, at); at += 4u;
  s->pad6 = snap_get32(src, at); at += 4u;
  s->pad7 = snap_get32(src, at); at += 4u;
  s->probe_clock = snap_get64(src, at); at += 8u;
  s->probe_enabled = snap_get32(src, at); at += 4u;
  s->probe_base = snap_get32(src, at); at += 4u;
  s->probe_lfsr = snap_get32(src, at); at += 4u;
  s->probe_div = snap_get32(src, at); at += 4u;
  at = snap_get_bytes(s->wram, src, at, XKQ_WRAM_BYTES);
  s->snes_enabled = (uint32_t)src[at]; at += 4u;
  s->snes_line = snap_get32(src, at); at += 4u;
  s->snes_horizontal = snap_get32(src, at); at += 4u;
  s->snes_vblank = snap_get32(src, at); at += 4u;
  s->snes_field = snap_get32(src, at); at += 4u;
  s->snes_region = snap_get32(src, at); at += 4u;
  s->snes_pending_frame = snap_get32(src, at); at += 4u;
  s->snes_nmitimen = snap_get32(src, at); at += 4u;
  s->snes_h_timer = snap_get32(src, at); at += 4u;
  s->snes_v_timer = snap_get32(src, at); at += 4u;
  s->snes_nmi_status = snap_get32(src, at); at += 4u;
  s->snes_irq_status = snap_get32(src, at); at += 4u;
  s->snes_ack_pending = snap_get32(src, at); at += 4u;
  s->snes_event_cursor = snap_get64(src, at); at += 8u;
  s->snes_pad_buttons = snap_get32(src, at); at += 4u;
  s->snes_input_head = snap_get32(src, at); at += 4u;
  s->snes_input_count = snap_get32(src, at); at += 4u;
  s->snes_input_has_last = snap_get32(src, at); at += 4u;
  s->snes_manual_latched = snap_get32(src, at); at += 4u;
  s->snes_manual_index = snap_get32(src, at); at += 4u;
  s->snes_manual_strobe = snap_get32(src, at); at += 4u;
  s->snes_pad_read_pending = snap_get32(src, at); at += 4u;
  s->snes_auto_captured = snap_get32(src, at); at += 4u;
  s->snes_auto_published = snap_get32(src, at); at += 4u;
  s->snes_auto_busy = snap_get32(src, at); at += 4u;
  s->snes_input_last_at = snap_get64(src, at); at += 8u;
  s->snes_input_applied = snap_get64(src, at); at += 8u;
  s->snes_auto_start_at = snap_get64(src, at); at += 8u;
  s->snes_auto_end_at = snap_get64(src, at); at += 8u;
  for (i = 0u; i < XKQ_SNES_INPUT_QUEUE_CAP; i++) { s->snes_input_at[i] = snap_get64(src, at); at += 8u; }
  for (i = 0u; i < XKQ_SNES_INPUT_QUEUE_CAP; i++) { s->snes_input_state[i] = snap_get32(src, at); at += 4u; }
  s->snes_input_reserved0 = snap_get32(src, at); at += 4u;
  s->snes_input_reserved = snap_get64(src, at); at += 8u;
  s->snes_input_reserved1 = snap_get64(src, at); at += 8u;
  s->snes_next_line_clock = snap_get64(src, at); at += 8u;
  s->snes_last_frame_clock = snap_get64(src, at); at += 8u;
  s->snes_frame_clock = snap_get64(src, at); at += 8u;
  s->snes_frame_time = snap_get64(src, at); at += 8u;
  s->snes_frame_id = snap_get64(src, at); at += 8u;
  at = snap_get_bytes(s->snes_framebuffer, src, at, XKQ_SNES_FRAME_BYTES);
  s->snes_ppu_inidisp = snap_get32(src, at); at += 4u;
  s->snes_ppu_bgmode = snap_get32(src, at); at += 4u;
  s->snes_ppu_bg1sc = snap_get32(src, at); at += 4u;
  s->snes_ppu_bg12nba = snap_get32(src, at); at += 4u;
  s->snes_ppu_vmain = snap_get32(src, at); at += 4u;
  s->snes_ppu_vram_addr = snap_get32(src, at); at += 4u;
  s->snes_ppu_cgram_addr = snap_get32(src, at); at += 4u;
  s->snes_ppu_cgram_latch = snap_get32(src, at); at += 4u;
  s->snes_ppu_cgram_write_high = snap_get32(src, at); at += 4u;
  s->snes_ppu_cgram_read_high = snap_get32(src, at); at += 4u;
  s->snes_ppu_tm = snap_get32(src, at); at += 4u;
  s->snes_ppu_read_pending = snap_get32(src, at); at += 4u;
  at = snap_get_bytes(s->snes_vram, src, at, XKQ_SNES_PPU_VRAM_BYTES);
  at = snap_get_bytes(s->snes_cgram, src, at, XKQ_SNES_PPU_CGRAM_BYTES);
  for (i = 0u; i < XKQ_SNES_DMA_CHANNELS; i++) {
    for (j = 0u; j < XKQ_SNES_DMA_REGS; j++) { s->snes_dma_regs[i][j] = snap_get32(src, at); at += 4u; }
  }
  for (i = 0u; i < XKQ_SNES_DMA_CHANNELS; i++) { s->snes_dma_remaining[i] = snap_get32(src, at); at += 4u; }
  s->snes_dma_pending_mask = snap_get32(src, at); at += 4u;
  s->snes_dma_active = snap_get32(src, at); at += 4u;
  s->snes_dma_channel = snap_get32(src, at); at += 4u;
  s->snes_dma_pattern_index = snap_get32(src, at); at += 4u;
  s->snes_dma_reserved0 = snap_get32(src, at); at += 4u;
  s->snes_dma_reserved1 = snap_get32(src, at); at += 4u;
  s->snes_dma_last_start = snap_get64(src, at); at += 8u;
  s->snes_dma_last_end = snap_get64(src, at); at += 8u;
  s->snes_dma_bytes_total = snap_get64(src, at); at += 8u;
  s->snes_audio_epoch = snap_get64(src, at); at += 8u;
  s->snes_audio_clock = snap_get64(src, at); at += 8u;
  s->snes_audio_samples_total = snap_get64(src, at); at += 8u;
  s->snes_audio_frame_origin_total = snap_get64(src, at); at += 8u;
  s->snes_audio_frame_samples = snap_get64(src, at); at += 8u;
  s->snes_audio_remainder = snap_get32(src, at); at += 4u;
  s->snes_audio_reserved = snap_get32(src, at); at += 4u;
  s->snes_wrmpya = snap_get32(src, at); at += 4u;
  s->snes_wrdiv = snap_get32(src, at); at += 4u;
  s->snes_rddiv = snap_get32(src, at); at += 4u;
  s->snes_rdmpy = snap_get32(src, at); at += 4u;
  s->snes_ppu_obsel = snap_get32(src, at); at += 4u;
  s->snes_ppu_oam_addr = snap_get32(src, at); at += 4u;
  s->snes_ppu_oam_latch = snap_get32(src, at); at += 4u;
  s->snes_ppu_bg2sc = snap_get32(src, at); at += 4u;
  s->snes_ppu_bg3sc = snap_get32(src, at); at += 4u;
  s->snes_ppu_bg34nba = snap_get32(src, at); at += 4u;
  s->snes_ppu_ofs_latch = snap_get32(src, at); at += 4u;
  s->snes_ppu_hofs_latch = snap_get32(src, at); at += 4u;
  for (i = 0u; i < 4u; i++) { s->snes_ppu_hofs[i] = snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 4u; i++) { s->snes_ppu_vofs[i] = snap_get32(src, at); at += 4u; }
  s->snes_ppu_log_count = snap_get32(src, at); at += 4u;
  for (i = 0u; i < XKQ_SNES_PPU_LOG_ENTRIES; i++) {
    s->snes_ppu_log[i][0] = snap_get32(src, at); at += 4u;
    s->snes_ppu_log[i][1] = snap_get32(src, at); at += 4u;
  }
  s->snes_ppu_w12sel = snap_get32(src, at); at += 4u;
  s->snes_ppu_w34sel = snap_get32(src, at); at += 4u;
  s->snes_ppu_wobjsel = snap_get32(src, at); at += 4u;
  for (i = 0u; i < 4u; i++) { s->snes_ppu_wh[i] = snap_get32(src, at); at += 4u; }
  s->snes_ppu_wbglog = snap_get32(src, at); at += 4u;
  s->snes_ppu_wobjlog = snap_get32(src, at); at += 4u;
  s->snes_ppu_ts = snap_get32(src, at); at += 4u;
  s->snes_ppu_tmw = snap_get32(src, at); at += 4u;
  s->snes_ppu_tsw = snap_get32(src, at); at += 4u;
  s->snes_ppu_cgwsel = snap_get32(src, at); at += 4u;
  s->snes_ppu_cgadsub = snap_get32(src, at); at += 4u;
  for (i = 0u; i < 3u; i++) { s->snes_ppu_fixed[i] = snap_get32(src, at); at += 4u; }
  s->snes_ppu_m7sel = snap_get32(src, at); at += 4u;
  for (i = 0u; i < 4u; i++) { s->snes_ppu_m7[i] = snap_get32(src, at); at += 4u; }
  s->snes_ppu_m7x = snap_get32(src, at); at += 4u;
  s->snes_ppu_m7y = snap_get32(src, at); at += 4u;
  s->snes_ppu_m7hofs = snap_get32(src, at); at += 4u;
  s->snes_ppu_m7vofs = snap_get32(src, at); at += 4u;
  s->snes_ppu_m7_latch = snap_get32(src, at); at += 4u;
  for (i = 0u; i < 3u; i++) { s->snes_ppu2_reserved[i] = snap_get32(src, at); at += 4u; }
  s->snes_hdma_enable = snap_get32(src, at); at += 4u;
  for (i = 0u; i < XKQ_SNES_DMA_CHANNELS; i++) { s->snes_hdma_state[i] = snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 3u; i++) { s->snes_hdma_reserved[i] = snap_get32(src, at); at += 4u; }
  at = snap_get_bytes(s->snes_oam, src, at, XKQ_SNES_OAM_BYTES);
  at = snap_get_bytes(s->snes_work_frame, src, at, XKQ_SNES_FRAME_BYTES);
  /* SPC700 */
  c->pc = (uint16_t)snap_get16(src, at); at += 2u;
  c->ctl = src[at]; at += 1u;
  c->flat = src[at]; at += 1u;
  c->a = src[at]; at += 1u;
  c->x = src[at]; at += 1u;
  c->y = src[at]; at += 1u;
  c->sp = src[at]; at += 1u;
  c->psw = src[at]; at += 1u;
  c->test = src[at]; at += 1u;
  c->dsp_addr = src[at]; at += 1u;
  at = snap_get_bytes(c->in, src, at, 4u);
  at = snap_get_bytes(c->out, src, at, 4u);
  at = snap_get_bytes(c->timer_target, src, at, 3u);
  at = snap_get_bytes(c->timer_stage, src, at, 3u);
  at = snap_get_bytes(c->timer_out, src, at, 3u);
  for (i = 0u; i < 3u; i++) { c->timer_div[i] = (uint16_t)snap_get16(src, at); at += 2u; }
  c->dsp_wr_flag = src[at]; at += 1u;
  c->dsp_wr_addr = src[at]; at += 1u;
  c->dsp_wr_val = src[at]; at += 1u;
  at = snap_get_bytes(c->pad0, src, at, 3u);
  c->cycles = snap_get64(src, at); at += 8u;
  at = snap_get_bytes(c->dsp_reg, src, at, 128u);
  at = snap_get_bytes(c->ram, src, at, 65536u);
  /* S-DSP */
  at = snap_get_bytes(d->reg, src, at, 128u);
  d->counter = snap_get32(src, at); at += 4u;
  d->echo_pos = snap_get32(src, at); at += 4u;
  d->kon_latch = snap_get32(src, at); at += 4u;
  d->out_l = (int32_t)snap_get32(src, at); at += 4u;
  d->out_r = (int32_t)snap_get32(src, at); at += 4u;
  for (i = 0u; i < 8u; i++) { d->fir_l[i] = (int32_t)snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 8u; i++) { d->fir_r[i] = (int32_t)snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 8u; i++) { d->v_addr[i] = (uint16_t)snap_get16(src, at); at += 2u; }
  for (i = 0u; i < 8u; i++) { d->v_counter[i] = snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 8u; i++) { d->v_env[i] = (int32_t)snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 8u; i++) { d->v_prev_out[i] = (int32_t)snap_get32(src, at); at += 4u; }
  for (i = 0u; i < 8u; i++) {
    for (j = 0u; j < 16u; j++) { d->v_buf[i][j] = (int32_t)snap_get32(src, at); at += 4u; }
  }
  for (i = 0u; i < 8u; i++) {
    for (j = 0u; j < 3u; j++) { d->v_hist[i][j] = (int32_t)snap_get32(src, at); at += 4u; }
  }
  at = snap_get_bytes(d->v_mode, src, at, 8u);
  at = snap_get_bytes(d->v_on, src, at, 8u);
  at = snap_get_bytes(d->v_kon_delay, src, at, 8u);
  at = snap_get_bytes(d->pad0, src, at, 8u);
  d->noise = snap_get32(src, at); at += 4u;
  s->snes_apu_cycles = snap_get64(src, at); at += 8u;
  s->snes_apu_dsp_n = snap_get64(src, at); at += 8u;
  at = snap_get_bytes(s->snes_audio_ring, src, at, XKQ_SNES_APU_RING_SAMPLES * 4u);
  /* Excluded fields back to their xkq_core_sys_init values (a restore into a used machine overwrites nothing else). */
  for (i = 0u; i < XKQ_TRACE_RECORDS; i++) {
    s->trace[i].t_start = 0u;
    s->trace[i].w0 = 0u;
    s->trace[i].w1 = 0u;
    s->trace[i].cost = 0u;
    s->trace[i].stall = 0u;
  }
  s->trace_count = 0u;
  s->trace_mark = 0u;
  s->trace_fold = 0xcbf29ce484222325ull;
  s->trace_overflow = 0u;
  s->sync_policy = 0u;
  s->snes_reserved0 = 0u;
  s->snes_reserved = 0u;
  s->snes_ppu_math_pad[0] = 0u;
  for (i = 0u; i < 256u; i++) {
    s->snes_line_obj_color[i] = 0u;
    s->snes_line_obj_prio[i] = 0u;
  }
  for (i = 0u; i < 8u; i++) s->snes_apu_pad[i] = 0u;
}

const char *xkq_core_sys_read_state(xkq_core_sys *s, const uint8_t *src, uint32_t len) {
  const char *refusal;
  if (s == (xkq_core_sys *)0 || src == (const uint8_t *)0 || len != XKQ_SNES_STATE_BYTES) return "snapshot.length";
  refusal = snap_payload_check(src);
  if (refusal != (const char *)0) return refusal;
  snap_commit(s, src);
  return (const char *)0;
}

uint32_t xkq_core_snes_snapshot_write(const xkq_core_snes *snes, uint32_t advanced, uint32_t last_audio_samples,
                                      uint64_t last_master_delta, uint8_t *dst, uint32_t cap, const char **refusal_out) {
  uint32_t i;
  uint32_t at;
  const char *why = (const char *)0;
  if (snes == (const xkq_core_snes *)0 || dst == (uint8_t *)0 || refusal_out == (const char **)0) return 0u;
  if (snes->state.snes_enabled == 0u) why = "snapshot.profile";
  else if (snes->state.fault != XKQ_FAULT_NONE) why = "snapshot.fault";
  else if (snes->rom.bytes == (const uint8_t *)0 || snes->rom.byte_count < XKQ_SNES_ROM_MIN_BYTES) why = "snapshot.content";
  else if (cap < XKQ_SNAPSHOT_BYTES) why = "snapshot.length";
  if (why != (const char *)0) {
    *refusal_out = why;
    return 0u;
  }
  for (i = 0u; i < 4u; i++) dst[i] = k_snap_magic[i];
  dst[SNAP_H_VERSION] = (uint8_t)XKQ_SNAPSHOT_VERSION;
  for (i = 0u; i < 3u; i++) dst[SNAP_H_ZERO + i] = 0u;
  at = sched_put32(dst, SNAP_H_HEADER_LEN, XKQ_SNAPSHOT_HEADER_BYTES);
  for (i = 0u; i < XKQ_SNAPSHOT_PROFILE_BYTES; i++) dst[SNAP_H_PROFILE + i] = k_snap_profile[i];
  at = sched_put32(dst, SNAP_H_CONTENT_SIZE, snes->rom.byte_count);
  at = sched_put32(dst, SNAP_H_CONTENT_CRC, xkq_core_crc32c(snes->rom.bytes, snes->rom.byte_count));
  at = sched_put32(dst, SNAP_H_ADVANCED, advanced);
  at = sched_put32(dst, SNAP_H_LAST_AUDIO, last_audio_samples);
  at = sched_put64(dst, SNAP_H_LAST_DELTA, last_master_delta);
  at = sched_put32(dst, SNAP_H_PAYLOAD_LEN, XKQ_SNES_STATE_BYTES);
  if (at != XKQ_SNAPSHOT_HEADER_BYTES ||
      xkq_core_sys_write_state(&snes->state, dst + XKQ_SNAPSHOT_HEADER_BYTES, cap - XKQ_SNAPSHOT_HEADER_BYTES) !=
          XKQ_SNES_STATE_BYTES) {
    *refusal_out = "snapshot.length";
    return 0u;
  }
  at = XKQ_SNAPSHOT_HEADER_BYTES + XKQ_SNES_STATE_BYTES;
  (void)sched_put32(dst, at, xkq_core_crc32c(dst, at));
  return XKQ_SNAPSHOT_BYTES;
}

const char *xkq_core_snes_snapshot_restore(xkq_core_snes *snes, const uint8_t *bytes, uint32_t size,
                                           uint32_t *advanced_out, uint32_t *last_audio_samples_out,
                                           uint64_t *last_master_delta_out) {
  const char *refusal;
  uint32_t i;
  if (snes == (xkq_core_snes *)0 || bytes == (const uint8_t *)0 || advanced_out == (uint32_t *)0 ||
      last_audio_samples_out == (uint32_t *)0 || last_master_delta_out == (uint64_t *)0) return "snapshot.length";
  if (size > XKQ_SNAPSHOT_BYTES) return "snapshot.trailing";
  if (size < XKQ_SNAPSHOT_BYTES) return "snapshot.length";
  if (snap_get32(bytes, XKQ_SNAPSHOT_BYTES - XKQ_SNAPSHOT_TRAILER_BYTES) !=
      xkq_core_crc32c(bytes, XKQ_SNAPSHOT_BYTES - XKQ_SNAPSHOT_TRAILER_BYTES)) return "snapshot.crc";
  for (i = 0u; i < 4u; i++) {
    if (bytes[i] != k_snap_magic[i]) return "snapshot.magic";
  }
  if (bytes[SNAP_H_VERSION] != (uint8_t)XKQ_SNAPSHOT_VERSION) return "snapshot.version";
  if (snap_get32(bytes, SNAP_H_HEADER_LEN) != XKQ_SNAPSHOT_HEADER_BYTES ||
      snap_get32(bytes, SNAP_H_PAYLOAD_LEN) != XKQ_SNES_STATE_BYTES) return "snapshot.length";
  if (snap_zero_bytes(bytes, SNAP_H_ZERO, 3u) == 0u) return "snapshot.reserved";
  for (i = 0u; i < XKQ_SNAPSHOT_PROFILE_BYTES; i++) {
    if (bytes[SNAP_H_PROFILE + i] != k_snap_profile[i]) return "snapshot.profile";
  }
  if (snes->state.snes_enabled == 0u || snes->rom.bytes == (const uint8_t *)0 ||
      snap_get32(bytes, SNAP_H_CONTENT_SIZE) != snes->rom.byte_count ||
      snap_get32(bytes, SNAP_H_CONTENT_CRC) != xkq_core_crc32c(snes->rom.bytes, snes->rom.byte_count)) return "snapshot.content";
  refusal = snap_payload_check(bytes + XKQ_SNAPSHOT_HEADER_BYTES);
  if (refusal != (const char *)0) return refusal;
  snap_commit(&snes->state, bytes + XKQ_SNAPSHOT_HEADER_BYTES);
  *advanced_out = snap_get32(bytes, SNAP_H_ADVANCED);
  *last_audio_samples_out = snap_get32(bytes, SNAP_H_LAST_AUDIO);
  *last_master_delta_out = snap_get64(bytes, SNAP_H_LAST_DELTA);
  return (const char *)0;
}
