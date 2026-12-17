/*
 * state_layout.h - the section table of the superfriendo_core_sys_write_state payload (plan 11-01, format superfriendo-save-v1).
 * Offsets are payload offsets (the snapshot header is not counted), little endian, contiguous from 0; the lengths sum to
 * SUPERFRIENDO_SNES_STATE_BYTES (528408). Derived BY HAND from the macros in c/core/sys.h and the write order in sched.inc and
 * sys.c (snes_write_state, snes_apu_write_state), never from running the code; the snap.layout-sum case sum-checks it and
 * anchors every data-array section with sentinels, and the first-divergence diff tool of plan 11-07 reuses it.
 *
 * Derivation (E0 = 131296 is where the S0 extension starts):
 *   system block 224 = clock block 56 + CPU 80 + 16 bus words 64 + probe 24; WRAM 131072 -> E0 = 224 + 131072 = 131296.
 *   extension = enable word 4, beam and IRQ words 48, event cursor 8, pad/input words 44, input times 32, input queue
 *   times 128, input queue states 64, input reserved 20, frame clocks 40, framebuffer 114688, PPU registers 48, VRAM 65536,
 *   CGRAM 512, DMA registers 352, DMA remaining 32, DMA control 24, DMA totals 24, audio model 48, multiply/divide 16, PPU2
 *   block 700 (registers 68, write log 512, window/colour/mode 7 words 108, mosaic word 4, SETINI word 4, BG4SC word 4), HDMA 48 (enable and states 36,
 *   wram port address 4, hdma reserved 4, ppu stat 4), OAM 544, work frame 114688, SPC700 (core 48, DSP register file 128, ARAM 65536), S-DSP 968 (registers 128,
 *   scalars 20, FIR 64, voice arrays 752, noise 4), APU counters 16, audio ring 32768.
 *   flags: 1 = a byte data array (the case writes sentinels into its first and last byte).
 */
#ifndef SUPERFRIENDO_STATE_LAYOUT_H
#define SUPERFRIENDO_STATE_LAYOUT_H

#include <stdint.h>

typedef struct superfriendo_state_section {
  const char *name;
  uint32_t offset;
  uint32_t length;
  uint32_t flags;
} superfriendo_state_section;

static const superfriendo_state_section k_superfriendo_state_sections[] = {
    {"clock_block", 0u, 56u, 0u},
    {"cpu", 56u, 80u, 0u},
    {"bus_words", 136u, 64u, 0u},
    {"probe", 200u, 24u, 0u},
    {"wram", 224u, 131072u, 1u},
    {"ext_enable", 131296u, 4u, 0u},
    {"beam_irq", 131300u, 48u, 0u},
    {"event_cursor", 131348u, 8u, 0u},
    {"pad_input", 131356u, 44u, 0u},
    {"input_times", 131400u, 32u, 0u},
    {"input_queue_at", 131432u, 128u, 0u},
    {"input_queue_state", 131560u, 64u, 0u},
    {"input_reserved", 131624u, 20u, 0u},
    {"frame_clocks", 131644u, 40u, 0u},
    {"framebuffer", 131684u, 114688u, 1u},
    {"ppu_registers", 246372u, 48u, 0u},
    {"vram", 246420u, 65536u, 1u},
    {"cgram", 311956u, 512u, 1u},
    {"dma_registers", 312468u, 352u, 0u},
    {"dma_remaining", 312820u, 32u, 0u},
    {"dma_control", 312852u, 24u, 0u},
    {"dma_totals", 312876u, 24u, 0u},
    {"audio_model", 312900u, 48u, 0u},
    {"muldiv", 312948u, 16u, 0u},
    {"ppu2_registers", 312964u, 68u, 0u},
    {"ppu_write_log", 313032u, 512u, 0u},
    {"ppu_window_math_m7", 313544u, 108u, 0u},
    {"ppu2_reserved", 313652u, 8u, 0u}, /* snes_ppu_mosaic at 313652, snes_ppu_setini at 313656 */
    {"ppu2_bg4sc", 313660u, 4u, 0u}, /* snes_ppu_bg4sc: $210A BG4SC, stored raw 8 bits */
    {"hdma_enable_state", 313664u, 36u, 0u},
    {"wram_port_addr", 313700u, 4u, 0u}, /* $2180-$2183 17-bit WRAM data-port address */
    {"hdma_reserved", 313704u, 4u, 0u}, /* the first former HDMA reserved word; Phase 61 renames it to snes_ppu_beam */
    {"snes_ppu_stat", 313708u, 4u, 0u}, /* STAT77: bit 0 time_over, bit 1 range_over, bit 2 oam_prio_enable, bits 9:3 oam_prio_base (bit 10 always 0) */
    {"oam", 313712u, 544u, 1u},
    {"work_frame", 314256u, 114688u, 1u},
    {"spc_core", 428944u, 48u, 0u},
    {"spc_dsp_registers", 428992u, 128u, 0u},
    {"aram", 429120u, 65536u, 1u},
    {"dsp_registers", 494656u, 128u, 0u},
    {"dsp_scalars", 494784u, 20u, 0u},
    {"dsp_fir", 494804u, 64u, 0u},
    {"dsp_voices", 494868u, 752u, 0u},
    {"dsp_noise", 495620u, 4u, 0u},
    {"apu_counters", 495624u, 16u, 0u},
    {"audio_ring", 495640u, 32768u, 1u},
};

#define SUPERFRIENDO_STATE_SECTION_COUNT ((uint32_t)(sizeof k_superfriendo_state_sections / sizeof k_superfriendo_state_sections[0]))

#endif /* SUPERFRIENDO_STATE_LAYOUT_H */
