/*
 * snap.inc - the S0 snapshot (plan 11-01, format superfriendo-save-v1): CRC-32C, the snapshot writer, superfriendo_core_sys_read_state
 * (the exact inverse of superfriendo_core_sys_write_state) and the staged restore. Included from sys.c as its LAST part so every
 * static helper above is visible; it is part of the unity core, so core-purity, the wasm object and the mutants see it.
 *
 * Layout and exclusion list: see the comment above SUPERFRIENDO_SNAPSHOT_VERSION in sys.h. Rules of this file: no libc, no local
 * arrays (the wasm object keeps no stack), no aggregate copies (loops), tables static const, every exported name superfriendo_core_*.
 * Refusal ids are static strings. The restore check order is size, trailer CRC, header fields, payload validation, commit.
 *
 * Payload offsets used by the validate pass (derived by hand from the write order, re-checked by the snap.layout-sum case
 * against consumer/state_layout.h): the system block is 224 bytes (clock block 56, CPU 80, bus words 64, probe 24) followed by
 * WRAM, so the S0 extension starts at SUPERFRIENDO_SYS_STATE_BYTES (131296).
 */

#define SNAP_CPU_AT 56u
#define SNAP_FLAT_AT 136u
#define SNAP_PAD0_AT 168u
#define SNAP_PAD1_AT 172u
#define SNAP_EXT_AT SUPERFRIENDO_SYS_STATE_BYTES
/* offsets inside the extension: enabled word 0; input reserved words 328..347; two former DMA reserved words, the
 * inverted $4201 latch at 181572 and the VRAM read buffer at 181576; audio reserved word 181648; PPU2 mosaic word, the $2133 SETINI word and the $210A BG4SC word (the 175-word PPU2
 * block starts at 181668, the mosaic word at +688, SETINI at +692); the $2180-$2183 WRAM port address, the
 * snes_ppu_beam word and the snes_ppu_stat word (+736) */
#define SNAP_EXT_INPUT_RESERVED_AT (SNAP_EXT_AT + 328u)
#define SNAP_EXT_WRIO_AT (SNAP_EXT_AT + 181572u)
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
static const uint8_t k_snap_profile[SUPERFRIENDO_SNAPSHOT_PROFILE_BYTES] = {
    's', '0', '-', 'n', 't', 's', 'c', '-', 'l', 'o', 'r', 'o', 'm', 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};

uint32_t superfriendo_core_crc32c(const uint8_t *bytes, uint32_t count) {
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

/* ---- validate pass: reads the buffer, assigns nothing ----
 * The per-field range table is in docs/checks.md ("Per-field range table") and in the comment block of tests/core/snap_cases.h; each
 * rule below carries its row. Payload offsets of the ranged fields are the section base from consumer/state_layout.h plus the
 * hand-counted delta of the write order; they were located once with a poke-and-find tool and every one of them is exercised by a
 * hostile-value case (a rule that read the wrong bytes could not refuse its poked field). */
#define SNAP_O_flat_bytes 140u
#define SNAP_O_memsel 144u
#define SNAP_O_hold_owner 148u
#define SNAP_O_latch_cpu 152u
#define SNAP_O_latch_ppu1 156u
#define SNAP_O_latch_ppu2 160u
#define SNAP_O_latch_cpuint 164u
#define SNAP_O_probe_enabled 208u
#define SNAP_O_snes_line 131300u
#define SNAP_O_snes_horizontal 131304u
#define SNAP_O_snes_vblank 131308u
#define SNAP_O_snes_field 131312u
#define SNAP_O_snes_region 131316u
#define SNAP_O_snes_pending_frame 131320u
#define SNAP_O_snes_nmitimen 131324u
#define SNAP_O_snes_h_timer 131328u
#define SNAP_O_snes_v_timer 131332u
#define SNAP_O_snes_nmi_status 131336u
#define SNAP_O_snes_irq_status 131340u
#define SNAP_O_snes_ack_pending 131344u
#define SNAP_O_snes_pad_buttons 131356u
#define SNAP_O_snes_input_head 131360u
#define SNAP_O_snes_input_count 131364u
#define SNAP_O_snes_input_has_last 131368u
#define SNAP_O_snes_manual_latched 131372u
#define SNAP_O_snes_manual_index 131376u
#define SNAP_O_snes_manual_strobe 131380u
#define SNAP_O_snes_pad_read_pending 131384u
#define SNAP_O_snes_auto_captured 131388u
#define SNAP_O_snes_auto_published 131392u
#define SNAP_O_snes_auto_busy 131396u
#define SNAP_O_snes_ppu_inidisp 246372u
#define SNAP_O_snes_ppu_bgmode 246376u
#define SNAP_O_snes_ppu_bg1sc 246380u
#define SNAP_O_snes_ppu_bg12nba 246384u
#define SNAP_O_snes_ppu_vmain 246388u
#define SNAP_O_snes_ppu_vram_addr 246392u
#define SNAP_O_snes_ppu_cgram_addr 246396u
#define SNAP_O_snes_ppu_cgram_latch 246400u
#define SNAP_O_snes_ppu_cgram_write_high 246404u
#define SNAP_O_snes_ppu_cgram_read_high 246408u
#define SNAP_O_snes_ppu_tm 246412u
#define SNAP_O_snes_ppu_read_pending 246416u
#define SNAP_O_snes_dma_remaining 312820u
#define SNAP_O_snes_dma_pending_mask 312852u
#define SNAP_O_snes_dma_active 312856u
#define SNAP_O_snes_dma_channel 312860u
#define SNAP_O_snes_dma_pattern_index 312864u
#define SNAP_O_snes_audio_remainder 312940u
#define SNAP_O_snes_audio_reserved 312944u
#define SNAP_O_snes_wrmpya 312948u
#define SNAP_O_snes_wrdiv 312952u
#define SNAP_O_snes_rddiv 312956u
#define SNAP_O_snes_rdmpy 312960u
#define SNAP_O_snes_ppu_obsel 312964u
#define SNAP_O_snes_ppu_oam_addr 312968u
#define SNAP_O_snes_ppu_oam_latch 312972u
#define SNAP_O_snes_ppu_bg2sc 312976u
#define SNAP_O_snes_ppu_bg3sc 312980u
#define SNAP_O_snes_ppu_bg34nba 312984u
#define SNAP_O_snes_ppu_ofs_latch 312988u
#define SNAP_O_snes_ppu_hofs_latch 312992u
#define SNAP_O_snes_ppu_hofs 312996u
#define SNAP_O_snes_ppu_vofs 313012u
#define SNAP_O_snes_ppu_log_count 313028u
#define SNAP_O_snes_ppu_w12sel 313544u
#define SNAP_O_snes_ppu_w34sel 313548u
#define SNAP_O_snes_ppu_wobjsel 313552u
#define SNAP_O_snes_ppu_wh 313556u
#define SNAP_O_snes_ppu_wbglog 313572u
#define SNAP_O_snes_ppu_wobjlog 313576u
#define SNAP_O_snes_ppu_ts 313580u
#define SNAP_O_snes_ppu_tmw 313584u
#define SNAP_O_snes_ppu_tsw 313588u
#define SNAP_O_snes_ppu_cgwsel 313592u
#define SNAP_O_snes_ppu_cgadsub 313596u
#define SNAP_O_snes_ppu_fixed 313600u
#define SNAP_O_snes_ppu_m7sel 313612u
#define SNAP_O_snes_ppu_m7 313616u
#define SNAP_O_snes_ppu_m7x 313632u
#define SNAP_O_snes_ppu_m7y 313636u
#define SNAP_O_snes_ppu_m7hofs 313640u
#define SNAP_O_snes_ppu_m7vofs 313644u
#define SNAP_O_snes_ppu_m7_latch 313648u
#define SNAP_O_snes_hdma_enable 313664u
#define SNAP_O_snes_hdma_state 313668u
#define SNAP_O_snes_input_state 131560u
#define SNAP_O_snes_dma_regs 312468u
#define SNAP_O_clock 0u
#define SNAP_O_snes_event_cursor 131348u
#define SNAP_O_snes_input_last_at 131400u
#define SNAP_O_snes_input_applied 131408u
#define SNAP_O_snes_auto_start_at 131416u
#define SNAP_O_snes_auto_end_at 131424u
#define SNAP_O_snes_input_at 131432u
#define SNAP_O_snes_next_line_clock 131644u
#define SNAP_O_snes_last_frame_clock 131652u
#define SNAP_O_snes_frame_id 131676u
#define SNAP_O_snes_audio_epoch 312900u
#define SNAP_O_snes_audio_clock 312908u
#define SNAP_O_snes_audio_samples_total 312916u
#define SNAP_O_snes_audio_frame_origin_total 312924u
#define SNAP_O_snes_apu_cycles 495624u
#define SNAP_O_snes_apu_dsp_n 495632u
#define SNAP_O_snes_spc_timer_out 428969u
#define SNAP_O_snes_spc_timer_div 428972u
#define SNAP_O_snes_spc_ctl 428946u
#define SNAP_O_snes_spc_dsp_wr_flag 428978u
#define SNAP_O_snes_spc_pad0 428981u
#define SNAP_O_snes_dsp_counter 494784u
#define SNAP_O_snes_dsp_echo_pos 494788u
#define SNAP_O_snes_dsp_kon_latch 494792u
#define SNAP_O_snes_dsp_out_l 494796u
#define SNAP_O_snes_dsp_out_r 494800u
#define SNAP_O_snes_dsp_fir_l 494804u
#define SNAP_O_snes_dsp_fir_r 494836u
#define SNAP_O_snes_dsp_v_counter 494884u
#define SNAP_O_snes_dsp_v_env 494916u
#define SNAP_O_snes_dsp_v_prev_out 494948u
#define SNAP_O_snes_dsp_v_buf 494980u
#define SNAP_O_snes_dsp_v_hist 495492u
#define SNAP_O_snes_dsp_v_mode 495588u
#define SNAP_O_snes_dsp_v_on 495596u
#define SNAP_O_snes_dsp_v_kon_delay 495604u
#define SNAP_O_snes_dsp_pad0 495612u
#define SNAP_O_snes_dsp_noise 495620u

/* Same-size serialized-field offset/order guard: one static assert per SNAP_O_* macro pins every
 * offset above. A same-size reorder of two fields (which the sizeof pin cannot see) or any other
 * offset change fails this build. A consistent reorder of the sequential writes in
 * snes_write_state/snap_commit that leaves every macro unchanged is NOT detected here; that needs a
 * golden serialized vector and is a stated limitation. */
_Static_assert(SNAP_O_flat_bytes == 140u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_memsel == 144u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_hold_owner == 148u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_latch_cpu == 152u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_latch_ppu1 == 156u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_latch_ppu2 == 160u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_latch_cpuint == 164u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_probe_enabled == 208u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_line == 131300u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_horizontal == 131304u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_vblank == 131308u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_field == 131312u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_region == 131316u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_pending_frame == 131320u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_nmitimen == 131324u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_h_timer == 131328u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_v_timer == 131332u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_nmi_status == 131336u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_irq_status == 131340u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ack_pending == 131344u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_pad_buttons == 131356u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_head == 131360u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_count == 131364u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_has_last == 131368u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_manual_latched == 131372u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_manual_index == 131376u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_manual_strobe == 131380u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_pad_read_pending == 131384u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_auto_captured == 131388u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_auto_published == 131392u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_auto_busy == 131396u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_inidisp == 246372u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_bgmode == 246376u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_bg1sc == 246380u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_bg12nba == 246384u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_vmain == 246388u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_vram_addr == 246392u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_cgram_addr == 246396u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_cgram_latch == 246400u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_cgram_write_high == 246404u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_cgram_read_high == 246408u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_tm == 246412u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_read_pending == 246416u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dma_remaining == 312820u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dma_pending_mask == 312852u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dma_active == 312856u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dma_channel == 312860u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dma_pattern_index == 312864u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_audio_remainder == 312940u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_audio_reserved == 312944u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_wrmpya == 312948u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_wrdiv == 312952u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_rddiv == 312956u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_rdmpy == 312960u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_obsel == 312964u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_oam_addr == 312968u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_oam_latch == 312972u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_bg2sc == 312976u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_bg3sc == 312980u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_bg34nba == 312984u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_ofs_latch == 312988u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_hofs_latch == 312992u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_hofs == 312996u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_vofs == 313012u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_log_count == 313028u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_w12sel == 313544u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_w34sel == 313548u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_wobjsel == 313552u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_wh == 313556u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_wbglog == 313572u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_wobjlog == 313576u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_ts == 313580u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_tmw == 313584u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_tsw == 313588u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_cgwsel == 313592u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_cgadsub == 313596u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_fixed == 313600u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7sel == 313612u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7 == 313616u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7x == 313632u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7y == 313636u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7hofs == 313640u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7vofs == 313644u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_ppu_m7_latch == 313648u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_hdma_enable == 313664u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_hdma_state == 313668u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_state == 131560u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dma_regs == 312468u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_clock == 0u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_event_cursor == 131348u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_last_at == 131400u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_applied == 131408u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_auto_start_at == 131416u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_auto_end_at == 131424u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_input_at == 131432u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_next_line_clock == 131644u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_last_frame_clock == 131652u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_frame_id == 131676u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_audio_epoch == 312900u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_audio_clock == 312908u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_audio_samples_total == 312916u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_audio_frame_origin_total == 312924u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_apu_cycles == 495624u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_apu_dsp_n == 495632u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_spc_timer_out == 428969u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_spc_timer_div == 428972u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_spc_ctl == 428946u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_spc_dsp_wr_flag == 428978u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_spc_pad0 == 428981u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_counter == 494784u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_echo_pos == 494788u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_kon_latch == 494792u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_out_l == 494796u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_out_r == 494800u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_fir_l == 494804u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_fir_r == 494836u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_counter == 494884u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_env == 494916u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_prev_out == 494948u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_buf == 494980u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_hist == 495492u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_mode == 495588u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_on == 495596u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_v_kon_delay == 495604u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_pad0 == 495612u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");
_Static_assert(SNAP_O_snes_dsp_noise == 495620u, "serialized field offset/order changed: a snapshot version decision and a write_state/read_state edit are required");

/* 1 when the n words at `at` (stride 4) are all at most max. */
static uint32_t snap_words_le(const uint8_t *src, uint32_t at, uint32_t n, uint32_t max) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    if (snap_get32(src, at + 4u * i) > max) return 0u;
  }
  return 1u;
}

/* 1 when the n signed words at `at` all lie in lo..hi. */
static uint32_t snap_words_in(const uint8_t *src, uint32_t at, uint32_t n, int32_t lo, int32_t hi) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    int32_t v = (int32_t)snap_get32(src, at + 4u * i);
    if (v < lo || v > hi) return 0u;
  }
  return 1u;
}

/* 1 when the n bytes at `at` are all at most max. */
static uint32_t snap_bytes_le(const uint8_t *src, uint32_t at, uint32_t n, uint32_t max) {
  uint32_t i;
  for (i = 0u; i < n; i++) {
    if ((uint32_t)src[at + i] > max) return 0u;
  }
  return 1u;
}

/* Scheduler rows: the conditions of snes_events_preflight (sys.c) evaluated at t = the payload clock, field by field in the same
 * order, plus the boundary invariants of an advance boundary: superfriendo_core_sys_run ends with sched_settle_to(clock), which processes every
 * line, input, auto-read and audio step due at or before the clock and then sets the event cursor and the audio clock to the clock, so
 * at a boundary event_cursor == audio_clock == clock and next_line_clock > clock (a state with a pending line is not a boundary state:
 * the catch-up would process it at its own earlier time, which the audio clock at the boundary forbids and faults). With both clocks
 * equal to t the audio projection adds nothing, so its overflow terms vanish. Returns 1 when the machine state is acceptable. */
static uint32_t snap_scheduler_ok(const uint8_t *src) {
  uint64_t t = snap_get64(src, SNAP_O_clock);
  uint64_t cursor = snap_get64(src, SNAP_O_snes_event_cursor);
  uint64_t total = snap_get64(src, SNAP_O_snes_audio_samples_total);
  uint64_t last_at = snap_get64(src, SNAP_O_snes_input_last_at);
  uint64_t applied = snap_get64(src, SNAP_O_snes_input_applied);
  uint64_t start_at = snap_get64(src, SNAP_O_snes_auto_start_at);
  uint64_t end_at = snap_get64(src, SNAP_O_snes_auto_end_at);
  uint32_t head = snap_get32(src, SNAP_O_snes_input_head);
  uint32_t count = snap_get32(src, SNAP_O_snes_input_count);
  uint32_t has_last = snap_get32(src, SNAP_O_snes_input_has_last);
  uint32_t busy = snap_get32(src, SNAP_O_snes_auto_busy);
  uint32_t i;
  if (snap_get32(src, SNAP_O_snes_line) >= SUPERFRIENDO_SNES_LINES_PER_FIELD || snap_get32(src, SNAP_O_snes_horizontal) >= SUPERFRIENDO_SNES_LINE_CLOCKS ||
      snap_get32(src, SNAP_O_snes_vblank) > 1u || snap_get32(src, SNAP_O_snes_pending_frame) > 1u || cursor != t ||
      snap_get64(src, SNAP_O_snes_next_line_clock) <= t) return 0u;
  if (snap_get64(src, SNAP_O_snes_audio_epoch) > snap_get64(src, SNAP_O_snes_audio_clock) ||
      snap_get64(src, SNAP_O_snes_audio_clock) != t ||
      snap_get32(src, SNAP_O_snes_audio_remainder) >= SNES_AUDIO_SAMPLE_DENOMINATOR ||
      snap_get64(src, SNAP_O_snes_audio_frame_origin_total) > total || snap_get64(src, SNAP_O_snes_apu_dsp_n) != total) return 0u;
  if (snap_get32(src, SNAP_O_snes_nmi_status) > 1u || snap_get32(src, SNAP_O_snes_irq_status) > 1u ||
      snap_get32(src, SNAP_O_snes_ack_pending) > 2u || snap_get32(src, SNAP_O_snes_h_timer) > 0x1FFu ||
      snap_get32(src, SNAP_O_snes_v_timer) > 0x1FFu) return 0u;
  if (head >= SUPERFRIENDO_SNES_INPUT_QUEUE_CAP || count > SUPERFRIENDO_SNES_INPUT_QUEUE_CAP || has_last > 1u ||
      snap_get32(src, SNAP_O_snes_pad_buttons) > SUPERFRIENDO_SNES_PAD_BUTTON_MASK ||
      snap_get32(src, SNAP_O_snes_manual_latched) > SUPERFRIENDO_SNES_PAD_BUTTON_MASK || snap_get32(src, SNAP_O_snes_manual_index) > 17u ||
      snap_get32(src, SNAP_O_snes_manual_strobe) > 1u || snap_get32(src, SNAP_O_snes_pad_read_pending) > 1u ||
      snap_get32(src, SNAP_O_snes_auto_captured) > 0xFFFFu || snap_get32(src, SNAP_O_snes_auto_published) > 0xFFFFu ||
      busy > 1u || last_at > SUPERFRIENDO_RUN_TARGET_MAX ||
      (has_last == 0u && (last_at != 0u || count != 0u)) || (count != 0u && last_at < cursor) ||
      (start_at != 0u && (busy != 0u || end_at < start_at)) || (busy != 0u && (start_at != 0u || end_at == 0u)) ||
      (busy == 0u && start_at == 0u && end_at != 0u) || (start_at != 0u && start_at < cursor) ||
      (end_at != 0u && end_at < cursor)) return 0u;
  {
    uint64_t previous = 0u;
    uint32_t due = 0u;
    for (i = 0u; i < count; i++) {
      uint32_t index = (head + i) % SUPERFRIENDO_SNES_INPUT_QUEUE_CAP;
      uint64_t event_at = snap_get64(src, SNAP_O_snes_input_at + 8u * index);
      if (event_at > SUPERFRIENDO_RUN_TARGET_MAX || event_at < cursor ||
          (snap_get32(src, SNAP_O_snes_input_state + 4u * index) & ~SUPERFRIENDO_SNES_PAD_BUTTON_MASK) != 0u ||
          (i != 0u && event_at < previous)) return 0u;
      previous = event_at;
      if (event_at <= t) due += 1u;
    }
    if ((count != 0u && (has_last == 0u || previous != last_at)) || (uint64_t)due > UINT64_MAX - applied) return 0u;
  }
  return 1u;
}

/* System, beam, PPU, multiply/divide and HDMA rows (beam and PPU rows beyond preflight are in the table). */
static uint32_t snap_device_words_ok(const uint8_t *src) {
  if (snap_get32(src, SNAP_O_flat_bytes) != 0u || snap_get32(src, SNAP_O_memsel) > 1u ||
      snap_get32(src, SNAP_O_hold_owner) > SUPERFRIENDO_HOLD_EXT1 || snap_words_le(src, SNAP_O_latch_cpu, 4u, 0xFFu) == 0u ||
      snap_get32(src, SNAP_O_probe_enabled) > 1u) return 0u;
  if (snap_get32(src, SNAP_O_snes_field) > 1u || snap_get32(src, SNAP_O_snes_region) != SUPERFRIENDO_SNES_REGION_NTSC ||
      (snap_get32(src, SNAP_O_snes_nmitimen) & ~0xB1u) != 0u) return 0u;
  if (snap_get32(src, SNAP_O_snes_ppu_inidisp) > 0x8Fu ||
      snap_words_le(src, SNAP_O_snes_ppu_bgmode, 4u, 0xFFu) == 0u || snap_get32(src, SNAP_O_snes_ppu_vmain) > 0xFFu ||
      snap_get32(src, SNAP_O_snes_ppu_vram_addr) > 0x7FFFu || snap_get32(src, SNAP_O_snes_ppu_cgram_addr) > 0xFFu ||
      snap_get32(src, SNAP_O_snes_ppu_cgram_latch) > 0xFFu || snap_get32(src, SNAP_O_snes_ppu_cgram_write_high) > 1u ||
      snap_get32(src, SNAP_O_snes_ppu_cgram_read_high) > 1u || snap_get32(src, SNAP_O_snes_ppu_tm) > 0xFFu ||
      snap_get32(src, SNAP_O_snes_ppu_read_pending) > 9u) return 0u;
  if (snap_get32(src, SNAP_O_snes_ppu_obsel) > 0xFFu || snap_get32(src, SNAP_O_snes_ppu_oam_addr) > 0x3FFu ||
      snap_get32(src, SNAP_O_snes_ppu_oam_latch) > 0xFFu || snap_get32(src, SNAP_O_snes_ppu_bg2sc) > 0xFFu ||
      snap_get32(src, SNAP_O_snes_ppu_bg3sc) > 0xFFu || snap_get32(src, SNAP_O_snes_ppu_bg34nba) > 0xFFu ||
      snap_get32(src, SNAP_O_snes_ppu_ofs_latch) > 0xFFu || snap_get32(src, SNAP_O_snes_ppu_hofs_latch) > 0xFFu ||
      snap_words_le(src, SNAP_O_snes_ppu_hofs, 4u, 0x3FFu) == 0u || snap_words_le(src, SNAP_O_snes_ppu_vofs, 4u, 0x3FFu) == 0u) return 0u;
  if (snap_words_le(src, SNAP_O_snes_ppu_w12sel, 3u, 0xFFu) == 0u || snap_words_le(src, SNAP_O_snes_ppu_wh, 4u, 0xFFu) == 0u ||
      snap_words_le(src, SNAP_O_snes_ppu_wbglog, 5u, 0xFFu) == 0u || snap_get32(src, SNAP_O_snes_ppu_cgwsel) > 0xFFu ||
      snap_get32(src, SNAP_O_snes_ppu_cgadsub) > 0xFFu || snap_words_le(src, SNAP_O_snes_ppu_fixed, 3u, 31u) == 0u ||
      snap_get32(src, SNAP_O_snes_ppu_m7sel) > 0xFFu || snap_words_le(src, SNAP_O_snes_ppu_m7, 4u, 0xFFFFu) == 0u ||
      snap_words_le(src, SNAP_O_snes_ppu_m7x, 4u, 0x1FFFu) == 0u || snap_get32(src, SNAP_O_snes_ppu_m7_latch) > 0xFFu) return 0u;
  if (snap_get32(src, SNAP_O_snes_wrmpya) > 0xFFu || snap_get32(src, SNAP_O_snes_wrdiv) > 0xFFFFu ||
      snap_get32(src, SNAP_O_snes_rddiv) > 0xFFFFu || snap_get32(src, SNAP_O_snes_rdmpy) > 0xFFFFu) return 0u;
  if (snap_get32(src, SNAP_O_snes_hdma_enable) > 0xFFu ||
      snap_words_le(src, SNAP_O_snes_hdma_state, SUPERFRIENDO_SNES_DMA_CHANNELS, 0x7F03u) == 0u) return 0u;
  /* every audio sample needs at least 512 clocks of elapsed time (4000 samples per 2684659 clocks), so the total cannot exceed the clock */
  if (snap_get64(src, SNAP_O_snes_audio_samples_total) > snap_get64(src, SNAP_O_clock)) return 0u;
  return 1u;
}

/* DMA rows: register widths, the pending mask, the active transfer and its per-channel counters. */
static uint32_t snap_dma_ok(const uint8_t *src) {
  uint32_t mask = snap_get32(src, SNAP_O_snes_dma_pending_mask);
  uint32_t active = snap_get32(src, SNAP_O_snes_dma_active);
  uint32_t channel = snap_get32(src, SNAP_O_snes_dma_channel);
  uint32_t c;
  if (snap_words_le(src, SNAP_O_snes_dma_regs, SUPERFRIENDO_SNES_DMA_CHANNELS * SUPERFRIENDO_SNES_DMA_REGS, 0xFFu) == 0u ||
      snap_words_le(src, SNAP_O_snes_dma_remaining, SUPERFRIENDO_SNES_DMA_CHANNELS, 65536u) == 0u || mask > 0xFFu || active > 1u ||
      channel > SUPERFRIENDO_SNES_DMA_CHANNELS || snap_get32(src, SNAP_O_snes_dma_pattern_index) > 3u) return 0u;
  if (active == 0u) return 1u;
  if (channel >= SUPERFRIENDO_SNES_DMA_CHANNELS || (mask & (1u << channel)) == 0u) return 0u;
  if (snap_get32(src, SNAP_O_snes_dma_pattern_index) >=
      (uint32_t)k_snes_dma_pattern_length[snap_get32(src, SNAP_O_snes_dma_regs + 4u * (channel * SUPERFRIENDO_SNES_DMA_REGS)) & 7u]) return 0u;
  for (c = 0u; c < SUPERFRIENDO_SNES_DMA_CHANNELS; c++) {
    uint32_t remaining = snap_get32(src, SNAP_O_snes_dma_remaining + 4u * c);
    uint32_t count = snap_get32(src, SNAP_O_snes_dma_regs + 4u * (c * SUPERFRIENDO_SNES_DMA_REGS + 5u)) |
                     (snap_get32(src, SNAP_O_snes_dma_regs + 4u * (c * SUPERFRIENDO_SNES_DMA_REGS + 6u)) << 8);
    if ((mask & (1u << c)) != 0u) {
      if (remaining == 0u || remaining > 65536u || (remaining & 0xFFFFu) != count) return 0u;
    } else if (remaining != 0u) {
      return 0u;
    }
  }
  return 1u;
}

/* SPC700 and S-DSP rows plus the SPC700 catch-up target. */
static uint32_t snap_audio_cpu_ok(const uint8_t *src) {
  uint32_t i;
  uint64_t total = snap_get64(src, SNAP_O_snes_audio_samples_total);
  uint64_t target = total * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE +
                    ((uint64_t)snap_get32(src, SNAP_O_snes_audio_remainder) * (uint64_t)SUPERFRIENDO_SNES_APU_SMP_PER_SAMPLE) /
                        SNES_AUDIO_SAMPLE_DENOMINATOR;
  if (snap_get64(src, SNAP_O_snes_apu_cycles) < target) return 0u;
  if (src[SNAP_O_snes_spc_ctl + 1u] != 0u || (src[SNAP_O_snes_spc_ctl] & ~0x87u) != 0u || src[SNAP_O_snes_spc_dsp_wr_flag] > 1u ||
      snap_bytes_le(src, SNAP_O_snes_spc_timer_out, 3u, 0xFu) == 0u) return 0u;
  for (i = 0u; i < 3u; i++) {
    if (snap_get16(src, SNAP_O_snes_spc_timer_div + 2u * i) >= (i == 2u ? 16u : 128u)) return 0u;
  }
  if (snap_get32(src, SNAP_O_snes_dsp_counter) > 0x77FFu || snap_get32(src, SNAP_O_snes_dsp_echo_pos) >= 30720u ||
      snap_get32(src, SNAP_O_snes_dsp_kon_latch) > 0xFFu || snap_get32(src, SNAP_O_snes_dsp_noise) > 0x7FFFu ||
      snap_words_le(src, SNAP_O_snes_dsp_v_counter, 8u, (16u << 12) - 1u) == 0u ||
      snap_words_in(src, SNAP_O_snes_dsp_v_env, 8u, 0, 0x7FF) == 0u ||
      snap_words_in(src, SNAP_O_snes_dsp_v_prev_out, 8u, -32768, 32767) == 0u ||
      snap_words_in(src, SNAP_O_snes_dsp_out_l, 2u, -32768, 32767) == 0u ||
      snap_words_in(src, SNAP_O_snes_dsp_fir_l, 16u, -16384, 16383) == 0u ||
      snap_words_in(src, SNAP_O_snes_dsp_v_buf, 128u, -16384, 16383) == 0u ||
      snap_words_in(src, SNAP_O_snes_dsp_v_hist, 24u, -16384, 16383) == 0u ||
      snap_bytes_le(src, SNAP_O_snes_dsp_v_mode, 8u, 3u) == 0u || snap_bytes_le(src, SNAP_O_snes_dsp_v_on, 8u, 1u) == 0u ||
      snap_bytes_le(src, SNAP_O_snes_dsp_v_kon_delay, 8u, 5u) == 0u) return 0u;
  return 1u;
}

static const char *snap_payload_check(const uint8_t *src) {
  if (snap_zero_bytes(src, SNAP_EXT_AT + 1u, 3u) == 0u) return "snapshot.reserved";
  if (snap_get32(src, SNAP_CPU_AT + 52u) != SUPERFRIENDO_FAULT_NONE || snap_get32(src, SNAP_CPU_AT + 48u) != 0u) return "snapshot.fault";
  if (cpu_state_ranges_ok(src + SNAP_CPU_AT) == 0u) return "snapshot.field";
  if (snap_get32(src, SNAP_FLAT_AT) != 0u) return "snapshot.field";
  if (snap_get32(src, SNAP_PAD0_AT) != 0u && snap_get32(src, SNAP_PAD0_AT) != 4u) return "snapshot.field";
  if (src[SNAP_EXT_AT] != 1u) return "snapshot.field";
  if (snap_get32(src, SNAP_EXT_HDMA_RESERVED_AT) > 0x1FFFFu) return "snapshot.field"; /* $2180-$2183 port address, 17 bits */
  if (snap_get32(src, SNAP_EXT_HDMA_RESERVED_AT + 4u) > 0x1FFFFFu) return "snapshot.field"; /* snes_ppu_beam: 21 packed bits */
  if (snap_get32(src, SNAP_EXT_HDMA_RESERVED_AT + 8u) > 0x3FFu) return "snapshot.field"; /* STAT77 flags and base */
  if (snap_get32(src, SNAP_EXT_PPU2_RESERVED_AT + 8u) > 0xFFu) return "snapshot.field";
  if (snap_words_le(src, SNAP_EXT_PPU2_RESERVED_AT, 2u, 0xFFu) == 0u) return "snapshot.field";
  if (snap_get32(src, SNAP_EXT_WRIO_AT) > 0xFFu) return "snapshot.field"; /* snes_wrio_inv: the inverted $4201 latch */
  if (snap_get32(src, SNAP_EXT_WRIO_AT + 4u) > 0xFFFFu) return "snapshot.field"; /* snes_vram_prefetch: one VRAM word */
  if (snap_zero_bytes(src, SNAP_PAD1_AT, 28u) == 0u || snap_zero_bytes(src, SNAP_EXT_INPUT_RESERVED_AT, 20u) == 0u ||
      snap_zero_bytes(src, SNAP_EXT_AUDIO_RESERVED_AT, 4u) == 0u ||
      snap_zero_bytes(src, SNAP_O_snes_spc_pad0, 3u) == 0u || snap_zero_bytes(src, SNAP_O_snes_dsp_pad0, 8u) == 0u) return "snapshot.reserved";
  if (snap_scheduler_ok(src) == 0u || snap_device_words_ok(src) == 0u || snap_dma_ok(src) == 0u ||
      snap_audio_cpu_ok(src) == 0u) return "snapshot.field";
  return (const char *)0;
}

/* ---- commit pass: every serialized field on its own line, in write order; then the excluded-field resets ---- */
static void snap_commit(superfriendo_core_sys *s, const uint8_t *src) {
  uint32_t at = 0u;
  uint32_t i;
  uint32_t j;
  superfriendo_core_spc700 *c = &s->snes_spc;
  superfriendo_core_dsp *d = &s->snes_dsp;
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
  at = snap_get_bytes(s->wram, src, at, SUPERFRIENDO_WRAM_BYTES);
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
  for (i = 0u; i < SUPERFRIENDO_SNES_INPUT_QUEUE_CAP; i++) { s->snes_input_at[i] = snap_get64(src, at); at += 8u; }
  for (i = 0u; i < SUPERFRIENDO_SNES_INPUT_QUEUE_CAP; i++) { s->snes_input_state[i] = snap_get32(src, at); at += 4u; }
  s->snes_input_reserved0 = snap_get32(src, at); at += 4u;
  s->snes_input_reserved = snap_get64(src, at); at += 8u;
  s->snes_input_reserved1 = snap_get64(src, at); at += 8u;
  s->snes_next_line_clock = snap_get64(src, at); at += 8u;
  s->snes_last_frame_clock = snap_get64(src, at); at += 8u;
  s->snes_frame_clock = snap_get64(src, at); at += 8u;
  s->snes_frame_time = snap_get64(src, at); at += 8u;
  s->snes_frame_id = snap_get64(src, at); at += 8u;
  at = snap_get_bytes(s->snes_framebuffer, src, at, SUPERFRIENDO_SNES_FRAME_BYTES);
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
  at = snap_get_bytes(s->snes_vram, src, at, SUPERFRIENDO_SNES_PPU_VRAM_BYTES);
  at = snap_get_bytes(s->snes_cgram, src, at, SUPERFRIENDO_SNES_PPU_CGRAM_BYTES);
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) {
    for (j = 0u; j < SUPERFRIENDO_SNES_DMA_REGS; j++) { s->snes_dma_regs[i][j] = snap_get32(src, at); at += 4u; }
  }
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) { s->snes_dma_remaining[i] = snap_get32(src, at); at += 4u; }
  s->snes_dma_pending_mask = snap_get32(src, at); at += 4u;
  s->snes_dma_active = snap_get32(src, at); at += 4u;
  s->snes_dma_channel = snap_get32(src, at); at += 4u;
  s->snes_dma_pattern_index = snap_get32(src, at); at += 4u;
  s->snes_wrio_inv = snap_get32(src, at); at += 4u;
  s->snes_vram_prefetch = snap_get32(src, at); at += 4u;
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
  for (i = 0u; i < SUPERFRIENDO_SNES_PPU_LOG_ENTRIES; i++) {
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
  s->snes_ppu_mosaic = snap_get32(src, at); at += 4u;
  s->snes_ppu_setini = snap_get32(src, at); at += 4u;
  s->snes_ppu_bg4sc = snap_get32(src, at); at += 4u;
  s->snes_hdma_enable = snap_get32(src, at); at += 4u;
  for (i = 0u; i < SUPERFRIENDO_SNES_DMA_CHANNELS; i++) { s->snes_hdma_state[i] = snap_get32(src, at); at += 4u; }
  s->snes_wram_port_addr = snap_get32(src, at); at += 4u;
  s->snes_ppu_beam = snap_get32(src, at); at += 4u;
  s->snes_ppu_stat = snap_get32(src, at); at += 4u;
  at = snap_get_bytes(s->snes_oam, src, at, SUPERFRIENDO_SNES_OAM_BYTES);
  at = snap_get_bytes(s->snes_work_frame, src, at, SUPERFRIENDO_SNES_FRAME_BYTES);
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
  at = snap_get_bytes(s->snes_audio_ring, src, at, SUPERFRIENDO_SNES_APU_RING_SAMPLES * 4u);
  /* Excluded fields back to their superfriendo_core_sys_init values (a restore into a used machine overwrites nothing else). */
  for (i = 0u; i < SUPERFRIENDO_TRACE_RECORDS; i++) {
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
  s->fault_code = 0u;
  s->fault_stage = 0u;
  s->fault_pc = 0u;
  s->fault_pbr = 0u;
  s->fault_opcode = 0u;
  s->fault_clock = 0u;
  s->cpu_opcode = 0u;
  s->fault_pad[0] = 0u;
  s->fault_pad[1] = 0u;
  s->fault_pad[2] = 0u;
  s->fault_pad[3] = 0u;
}

const char *superfriendo_core_sys_read_state(superfriendo_core_sys *s, const uint8_t *src, uint32_t len) {
  const char *refusal;
  if (s == (superfriendo_core_sys *)0 || src == (const uint8_t *)0 || len != SUPERFRIENDO_SNES_STATE_BYTES) return "snapshot.length";
  refusal = snap_payload_check(src);
  if (refusal != (const char *)0) return refusal;
  snap_commit(s, src);
  return (const char *)0;
}

/* Snapshot gate (B3, D-07): a snapshot exists for the LoROM no-battery profile only. A cart profile with another mapping is
 * refused as snapshot.profile and the battery profile as snapshot.sram-unsupported (a snapshot would omit cartridge RAM), before
 * any size query, by the facade and again by the core writer and restore. */
const char *superfriendo_core_snes_snapshot_refusal(const superfriendo_core_snes *snes) {
  if (snes == (const superfriendo_core_snes *)0) return "snapshot.profile";
  if (snes->cart.mapping != 0u) return "snapshot.profile";
  if (snes->cart.sram_allowed != 0u) return "snapshot.sram-unsupported";
  return (const char *)0;
}

uint32_t superfriendo_core_snes_snapshot_write(const superfriendo_core_snes *snes, uint32_t advanced, uint32_t last_audio_samples,
                                      uint64_t last_master_delta, uint8_t *dst, uint32_t cap, const char **refusal_out) {
  uint32_t i;
  uint32_t at;
  const char *why = (const char *)0;
  if (snes == (const superfriendo_core_snes *)0 || dst == (uint8_t *)0 || refusal_out == (const char **)0) return 0u;
  if (superfriendo_core_snes_snapshot_refusal(snes) != (const char *)0) {
    *refusal_out = superfriendo_core_snes_snapshot_refusal(snes);
    return 0u;
  }
  if (snes->state.snes_enabled == 0u) why = "snapshot.profile";
  else if (snes->state.fault != SUPERFRIENDO_FAULT_NONE) why = "snapshot.fault";
  else if (snes->rom.bytes == (const uint8_t *)0 || snes->rom.byte_count < SUPERFRIENDO_SNES_ROM_MIN_BYTES) why = "snapshot.content";
  else if (cap < SUPERFRIENDO_SNAPSHOT_BYTES) why = "snapshot.length";
  if (why != (const char *)0) {
    *refusal_out = why;
    return 0u;
  }
  for (i = 0u; i < 4u; i++) dst[i] = k_snap_magic[i];
  dst[SNAP_H_VERSION] = (uint8_t)SUPERFRIENDO_SNAPSHOT_VERSION;
  for (i = 0u; i < 3u; i++) dst[SNAP_H_ZERO + i] = 0u;
  at = sched_put32(dst, SNAP_H_HEADER_LEN, SUPERFRIENDO_SNAPSHOT_HEADER_BYTES);
  for (i = 0u; i < SUPERFRIENDO_SNAPSHOT_PROFILE_BYTES; i++) dst[SNAP_H_PROFILE + i] = k_snap_profile[i];
  at = sched_put32(dst, SNAP_H_CONTENT_SIZE, snes->rom.byte_count);
  at = sched_put32(dst, SNAP_H_CONTENT_CRC, superfriendo_core_crc32c(snes->rom.bytes, snes->rom.byte_count));
  at = sched_put32(dst, SNAP_H_ADVANCED, advanced);
  at = sched_put32(dst, SNAP_H_LAST_AUDIO, last_audio_samples);
  at = sched_put64(dst, SNAP_H_LAST_DELTA, last_master_delta);
  at = sched_put32(dst, SNAP_H_PAYLOAD_LEN, SUPERFRIENDO_SNES_STATE_BYTES);
  if (at != SUPERFRIENDO_SNAPSHOT_HEADER_BYTES ||
      superfriendo_core_sys_write_state(&snes->state, dst + SUPERFRIENDO_SNAPSHOT_HEADER_BYTES, cap - SUPERFRIENDO_SNAPSHOT_HEADER_BYTES) !=
          SUPERFRIENDO_SNES_STATE_BYTES) {
    *refusal_out = "snapshot.length";
    return 0u;
  }
  at = SUPERFRIENDO_SNAPSHOT_HEADER_BYTES + SUPERFRIENDO_SNES_STATE_BYTES;
  (void)sched_put32(dst, at, superfriendo_core_crc32c(dst, at));
  return SUPERFRIENDO_SNAPSHOT_BYTES;
}

const char *superfriendo_core_snes_snapshot_restore(superfriendo_core_snes *snes, const uint8_t *bytes, uint32_t size,
                                           uint32_t *advanced_out, uint32_t *last_audio_samples_out,
                                           uint64_t *last_master_delta_out) {
  const char *refusal;
  uint32_t i;
  if (snes == (superfriendo_core_snes *)0 || bytes == (const uint8_t *)0 || advanced_out == (uint32_t *)0 ||
      last_audio_samples_out == (uint32_t *)0 || last_master_delta_out == (uint64_t *)0) return "snapshot.length";
  if (superfriendo_core_snes_snapshot_refusal(snes) != (const char *)0) return superfriendo_core_snes_snapshot_refusal(snes);
  if (size > SUPERFRIENDO_SNAPSHOT_BYTES) return "snapshot.trailing";
  if (size < SUPERFRIENDO_SNAPSHOT_BYTES) return "snapshot.length";
  if (snap_get32(bytes, SUPERFRIENDO_SNAPSHOT_BYTES - SUPERFRIENDO_SNAPSHOT_TRAILER_BYTES) !=
      superfriendo_core_crc32c(bytes, SUPERFRIENDO_SNAPSHOT_BYTES - SUPERFRIENDO_SNAPSHOT_TRAILER_BYTES)) return "snapshot.crc";
  for (i = 0u; i < 4u; i++) {
    if (bytes[i] != k_snap_magic[i]) return "snapshot.magic";
  }
  if (bytes[SNAP_H_VERSION] != (uint8_t)SUPERFRIENDO_SNAPSHOT_VERSION) return "snapshot.version";
  if (snap_get32(bytes, SNAP_H_HEADER_LEN) != SUPERFRIENDO_SNAPSHOT_HEADER_BYTES ||
      snap_get32(bytes, SNAP_H_PAYLOAD_LEN) != SUPERFRIENDO_SNES_STATE_BYTES) return "snapshot.length";
  if (snap_zero_bytes(bytes, SNAP_H_ZERO, 3u) == 0u) return "snapshot.reserved";
  for (i = 0u; i < SUPERFRIENDO_SNAPSHOT_PROFILE_BYTES; i++) {
    if (bytes[SNAP_H_PROFILE + i] != k_snap_profile[i]) return "snapshot.profile";
  }
  if (snes->state.snes_enabled == 0u || snes->rom.bytes == (const uint8_t *)0 ||
      snap_get32(bytes, SNAP_H_CONTENT_SIZE) != snes->rom.byte_count ||
      snap_get32(bytes, SNAP_H_CONTENT_CRC) != superfriendo_core_crc32c(snes->rom.bytes, snes->rom.byte_count)) return "snapshot.content";
  refusal = snap_payload_check(bytes + SUPERFRIENDO_SNAPSHOT_HEADER_BYTES);
  if (refusal != (const char *)0) return refusal;
  /* facade-only scalars (facade.c: advanced gates superfriendo_read_video and superfriendo_read_audio; last_audio_samples is a ring read of at most
   * 8192 samples that all exist; last_master_delta is a part of the clock): validated against the payload, then returned */
  if (snap_get32(bytes, SNAP_H_ADVANCED) > 1u ||
      (snap_get32(bytes, SNAP_H_ADVANCED) == 1u) != (snap_get64(bytes, SUPERFRIENDO_SNAPSHOT_HEADER_BYTES + SNAP_O_clock) > 0u) ||
      snap_get32(bytes, SNAP_H_LAST_AUDIO) > SUPERFRIENDO_SNES_APU_RING_SAMPLES ||
      (uint64_t)snap_get32(bytes, SNAP_H_LAST_AUDIO) > snap_get64(bytes, SUPERFRIENDO_SNAPSHOT_HEADER_BYTES + SNAP_O_snes_audio_samples_total) ||
      snap_get64(bytes, SNAP_H_LAST_DELTA) > snap_get64(bytes, SUPERFRIENDO_SNAPSHOT_HEADER_BYTES + SNAP_O_clock)) return "snapshot.facade";
  snap_commit(&snes->state, bytes + SUPERFRIENDO_SNAPSHOT_HEADER_BYTES);
  /* The admission descriptor (Phase 53, ADMIT-02) is envelope storage, never serialized: restore zeroes it field by field,
   * like the excluded fault provenance, so a restored machine records no admission until it is loaded again. snap_commit
   * takes only the state pointer, so this reset cannot live there. No memset (the core must stay import-free). */
  snes->cart.admit.source_bytes = 0u;
  snes->cart.admit.mapped_bytes = 0u;
  snes->cart.admit.mapping = 0u;
  snes->cart.admit.mapping_source = 0u;
  snes->cart.admit.region_source = 0u;
  snes->cart.admit.size_source = 0u;
  snes->cart.admit.reserved[0] = 0u;
  snes->cart.admit.reserved[1] = 0u;
  snes->cart.admit.reserved[2] = 0u;
  snes->cart.admit.reserved[3] = 0u;
  *advanced_out = snap_get32(bytes, SNAP_H_ADVANCED);
  *last_audio_samples_out = snap_get32(bytes, SNAP_H_LAST_AUDIO);
  *last_master_delta_out = snap_get64(bytes, SNAP_H_LAST_DELTA);
  return (const char *)0;
}
