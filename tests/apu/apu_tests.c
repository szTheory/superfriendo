/*
 * apu_tests.c - white-box tests of the standalone APU units (plan 07-03; APU-01..03). Each case prints
 * `CASE name` when all of its assertions hold and `FAIL name: detail` otherwise; checks/apu-tests.sh compares the
 * list of CASE lines with checks/apu-tests.expected (a missing, extra or renamed case fails the row).
 * Oracles are hand-derived from the documented behaviour (cycle counts of NOP, timer periods and targets, the
 * documented upload protocol); no output of another emulator is used. `dsp-source-register-access` follows M-DSP-1
 * in docs/apu/source-map.md; writable-byte readback is standalone model behavior. -DSUPERFRIENDO_APU_PLANT_FAILURE and
 * -DSUPERFRIENDO_APU_PLANT_DSP_REGISTER_FAILURE flip isolated oracles for checks/apu-tests.sh --control.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spc700.h"

static superfriendo_core_spc700 core;
static int failed;
static int case_failed;
#ifdef SUPERFRIENDO_APU_TAP
static unsigned tap_case;
#endif

static void check(const char *name, int cond, const char *what, long a, long b) {
  if (!cond) {
#ifdef SUPERFRIENDO_APU_TAP
    printf("# FAIL %s: %s (%ld vs %ld)\n", name, what, a, b);
#else
    printf("FAIL %s: %s (%ld vs %ld)\n", name, what, a, b);
#endif
    case_failed = 1;
  }
}
static void begin(void) { case_failed = 0; }
static void end(const char *name) {
#ifdef SUPERFRIENDO_APU_TAP
  tap_case++;
  if (case_failed) { failed = 1; printf("not ok %u - %s\n", tap_case, name); }
  else printf("ok %u - %s\n", tap_case, name);
#else
  if (case_failed) failed = 1; else printf("CASE %s\n", name);
#endif
}

static void put(uint16_t addr, const uint8_t *code, uint32_t n) {
  uint32_t i;
  for (i = 0; i < n; i++) core.ram[(uint16_t)(addr + i)] = code[i];
}

/* steps until out[n] == v; returns the number of instructions run, or -1 after `limit` */
static long step_until_out(uint32_t n, uint8_t v, long limit) {
  long i;
  for (i = 0; i < limit; i++) {
    if (core.out[n] == v) return i;
    superfriendo_core_spc700_step(&core);
  }
  return core.out[n] == v ? limit : -1;
}

/* the main-CPU side of the documented upload protocol */
static int host_block(uint16_t addr, const uint8_t *data, uint32_t len, uint8_t cmd) {
  uint32_t i;
  superfriendo_core_spc700_port_write(&core, 2, (uint8_t)(addr & 0xFFu));
  superfriendo_core_spc700_port_write(&core, 3, (uint8_t)(addr >> 8));
  superfriendo_core_spc700_port_write(&core, 1, 1);
  superfriendo_core_spc700_port_write(&core, 0, cmd);
  if (step_until_out(0, cmd, 200) < 0) return 0;
  for (i = 0; i < len; i++) {
    superfriendo_core_spc700_port_write(&core, 1, data[i]);
    superfriendo_core_spc700_port_write(&core, 0, (uint8_t)i);
    if (step_until_out(0, (uint8_t)i, 200) < 0) return 0;
  }
  return 1;
}
static int host_exec(uint16_t addr, uint8_t cmd) {
  superfriendo_core_spc700_port_write(&core, 2, (uint8_t)(addr & 0xFFu));
  superfriendo_core_spc700_port_write(&core, 3, (uint8_t)(addr >> 8));
  superfriendo_core_spc700_port_write(&core, 1, 0);
  superfriendo_core_spc700_port_write(&core, 0, cmd);
  if (step_until_out(0, cmd, 200) < 0) return 0;
  return 1;
}
/* The boot routine zeroes zero page before it signals ready, so the wait is several hundred instructions. */
#define READY_STEPS 1000

static void boot(void) {
  superfriendo_core_spc700_init(&core);
  superfriendo_core_spc700_reset(&core);
}

/* tiny program: MOV A,#$5A; MOV $F6,A; MOV A,#$A5; MOV $F7,A; BRA self */
static const uint8_t prog_marker[] = { 0xE8, 0x5A, 0xC4, 0xF6, 0xE8, 0xA5, 0xC4, 0xF7, 0x2F, 0xFE };

static void t_boot_signature(void) {
  long n;
  begin();
  boot();
  check("boot-signature", core.pc == 0xFFC0u, "reset PC from the ROM vector", core.pc, 0xFFC0);
  check("boot-signature", core.sp == 0 && core.psw == 0 && (core.ctl & 0x80), "reset state: SP 0, PSW 0, boot ROM enabled", core.sp, 0);
  n = step_until_out(1, 0xBB, READY_STEPS);
  check("boot-signature", core.sp == 0xEF, "the boot routine sets SP $EF", core.sp, 0xEF);
  check("boot-signature", n >= 0, "port 1 shows $BB", n, 0);
  check("boot-signature", core.out[0] == 0xAA, "port 0 shows $AA", core.out[0], 0xAA);
  end("boot-signature");
}

static void t_upload_and_execute(void) {
  uint32_t i;
  begin();
  boot();
  check("upload-and-execute", step_until_out(1, 0xBB, READY_STEPS) >= 0, "ready signature", 0, 0);
  check("upload-and-execute", host_block(0x0200, prog_marker, sizeof prog_marker, 0xCC), "block transfer", 0, 0);
  check("upload-and-execute", host_exec(0x0200, (uint8_t)(sizeof prog_marker + 1u)), "execute command acknowledged", 0, 0);
  for (i = 0; i < 40u; i++) superfriendo_core_spc700_step(&core);
  for (i = 0; i < sizeof prog_marker; i++) check("upload-and-execute", core.ram[0x200u + i] == prog_marker[i], "uploaded byte", core.ram[0x200u + i], prog_marker[i]);
  check("upload-and-execute", core.ram[0x200u + sizeof prog_marker] == 0, "no byte past the block", core.ram[0x200u + sizeof prog_marker], 0);
  check("upload-and-execute", core.out[2] == 0x5A && core.out[3] == 0xA5, "uploaded program ran and wrote the ports", core.out[2], 0x5A);
  check("upload-and-execute", core.pc >= 0x0200u && core.pc < 0x020Au, "PC is inside the uploaded program", core.pc, 0x200);
  end("upload-and-execute");
}

static void t_upload_two_blocks(void) {
  static const uint8_t b1[] = { 1, 2, 3 };
  static const uint8_t b2[] = { 9, 8, 7, 6 };
  uint32_t i;
  begin();
  boot();
  check("upload-two-blocks", step_until_out(1, 0xBB, READY_STEPS) >= 0, "ready signature", 0, 0);
  check("upload-two-blocks", host_block(0x0300, b1, 3, 0xCC), "block 1", 0, 0);
  check("upload-two-blocks", host_block(0x0400, b2, 4, 4), "block 2 (new header after 3 bytes)", 0, 0);
  check("upload-two-blocks", host_block(0x0200, prog_marker, sizeof prog_marker, 6), "block 3 (program)", 0, 0);
  check("upload-two-blocks", host_exec(0x0200, 12), "execute", 0, 0);
  for (i = 0; i < 40u; i++) superfriendo_core_spc700_step(&core);
  for (i = 0; i < 3u; i++) check("upload-two-blocks", core.ram[0x300u + i] == b1[i], "block 1 byte", core.ram[0x300u + i], b1[i]);
  for (i = 0; i < 4u; i++) check("upload-two-blocks", core.ram[0x400u + i] == b2[i], "block 2 byte", core.ram[0x400u + i], b2[i]);
  check("upload-two-blocks", core.out[2] == 0x5A, "program of block 3 ran", core.out[2], 0x5A);
  end("upload-two-blocks");
}

static void t_upload_index_wrap(void) {
  static uint8_t big[300];
  uint32_t i;
  begin();
  boot();
  for (i = 0; i < 300u; i++) big[i] = (uint8_t)(i * 7u + 3u);
  check("upload-index-wrap", step_until_out(1, 0xBB, READY_STEPS) >= 0, "ready signature", 0, 0);
  check("upload-index-wrap", host_block(0x1000, big, 300, 0xCC), "300-byte block (index wraps past 255)", 0, 0);
  for (i = 0; i < 300u; i++) check("upload-index-wrap", core.ram[0x1000u + i] == big[i], "block byte", core.ram[0x1000u + i], big[i]);
  check("upload-index-wrap", core.ram[0x1000u + 300u] == 0, "no byte past the block", core.ram[0x1000u + 300u], 0);
  check("upload-index-wrap", core.ram[0x0FFFu] == 0, "no byte before the block", core.ram[0x0FFFu], 0);
  end("upload-index-wrap");
}

/* $02-$EF belong to the upload, not to the boot routine: only $00-$01 hold its entry pointer. */
static void t_upload_to_page_zero(void) {
  static const uint8_t block[] = { 0x11, 0x22, 0x33 };
  uint32_t i;
  begin();
  boot();
  check("upload-to-page-zero", step_until_out(1, 0xBB, READY_STEPS) >= 0, "ready signature", 0, 0);
  check("upload-to-page-zero", host_block(0x0002, block, 3, 0xCC), "block transfer", 0, 0);
  for (i = 0; i < 40u; i++) superfriendo_core_spc700_step(&core);
  for (i = 0; i < 3u; i++) check("upload-to-page-zero", core.ram[0x02u + i] == block[i], "uploaded byte", core.ram[0x02u + i], block[i]);
  end("upload-to-page-zero");
}

/* A jump to $FFC0 runs the whole boot routine again: zero page up to $EF is cleared, RAM above it is kept. The
 * uploaded program dirties $02, $10 and $EF (MOV dp,#$77, immediate first) and jumps to $FFC0 (JMP !abs). The execute
 * command is not $CC, so the re-entered routine waits for the main CPU instead of taking the same header again. */
static void t_reentry_clears_page_zero(void) {
  static const uint8_t prog[] = { 0x8F, 0x77, 0x02, 0x8F, 0x77, 0x10, 0x8F, 0x77, 0xEF, 0x5F, 0xC0, 0xFF };
  uint32_t i;
  begin();
  boot();
  check("reentry-clears-page-zero", step_until_out(1, 0xBB, READY_STEPS) >= 0, "ready signature", 0, 0);
  check("reentry-clears-page-zero", host_block(0x0200, prog, sizeof prog, 0xCC), "block transfer", 0, 0);
  check("reentry-clears-page-zero", host_exec(0x0200, (uint8_t)(sizeof prog + 1u)), "execute command acknowledged", 0, 0);
  check("reentry-clears-page-zero", step_until_out(0, 0xAA, READY_STEPS) >= 0, "ready signature again", core.out[0], 0xAA);
  check("reentry-clears-page-zero", core.ram[0x02] == 0, "$02 cleared", core.ram[0x02], 0);
  check("reentry-clears-page-zero", core.ram[0x10] == 0, "$10 cleared", core.ram[0x10], 0);
  check("reentry-clears-page-zero", core.ram[0xEF] == 0, "$EF cleared", core.ram[0xEF], 0);
  for (i = 0; i < sizeof prog; i++) check("reentry-clears-page-zero", core.ram[0x0200u + i] == prog[i], "RAM above page zero kept", core.ram[0x0200u + i], prog[i]);
  end("reentry-clears-page-zero");
}

/* The main CPU may write port 1 as soon as it sees the command echo, because its first data byte goes there
 * (development manual, data transfer procedure D.2, steps 7 and 8), so the routine must take port 1 before it echoes.
 * `delay` counts the SMP instructions run after the one that made the echo visible before the main CPU writes; 0 is the
 * tightest timing there is. The first byte is 0, which a late read of port 1 takes as "execute". The delayed control
 * sends the same block and passes whichever side of the echo port 1 is read on. */
static void upload_first_byte(const char *name, uint32_t delay) {
  static const uint8_t block[] = { 0x00, 0x5A, 0xA5 };
  uint32_t i;
  begin();
  boot();
  check(name, step_until_out(1, 0xBB, READY_STEPS) >= 0, "ready signature", 0, 0);
  superfriendo_core_spc700_port_write(&core, 2, 0x00);
  superfriendo_core_spc700_port_write(&core, 3, 0x03);
  superfriendo_core_spc700_port_write(&core, 1, 1);
  superfriendo_core_spc700_port_write(&core, 0, 0xCC);
  check(name, step_until_out(0, 0xCC, 200) >= 0, "command echo", core.out[0], 0xCC);
  for (i = 0; i < delay; i++) superfriendo_core_spc700_step(&core);
  for (i = 0; i < sizeof block; i++) {
    superfriendo_core_spc700_port_write(&core, 1, block[i]);
    superfriendo_core_spc700_port_write(&core, 0, (uint8_t)i);
    check(name, step_until_out(0, (uint8_t)i, 200) >= 0, "index echo", core.out[0], (long)i);
  }
  for (i = 0; i < sizeof block; i++) check(name, core.ram[0x300u + i] == block[i], "uploaded byte", core.ram[0x300u + i], block[i]);
  end(name);
}

static void t_ports_directions(void) {
  /* MOV A,$F4; MOV $F5,A; MOV A,$F6; MOV $F7,A */
  static const uint8_t code[] = { 0xE4, 0xF4, 0xC4, 0xF5, 0xE4, 0xF6, 0xC4, 0xF7 };
  begin();
  superfriendo_core_spc700_init(&core);
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;
  superfriendo_core_spc700_port_write(&core, 0, 0x11);
  superfriendo_core_spc700_port_write(&core, 2, 0x22);
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  check("ports-directions", core.a == 0x22, "SMP reads what the main CPU wrote at port 2", core.a, 0x22);
  check("ports-directions", superfriendo_core_spc700_port_read(&core, 1) == 0x11, "main CPU reads what the SMP wrote at port 1", superfriendo_core_spc700_port_read(&core, 1), 0x11);
  check("ports-directions", superfriendo_core_spc700_port_read(&core, 3) == 0x22, "main CPU reads port 3", superfriendo_core_spc700_port_read(&core, 3), 0x22);
  check("ports-directions", superfriendo_core_spc700_port_read(&core, 0) == 0, "an SMP-side port that was never written reads 0", superfriendo_core_spc700_port_read(&core, 0), 0);
  check("ports-directions", core.in[0] == 0x11 && core.ram[0xF4] == 0 && core.ram[0xF5] == 0, "the two sets are separate and not RAM", core.in[0], 0x11);
  end("ports-directions");
}

static void t_ports_clear(void) {
  /* MOV A,#$10; MOV $F1,A; MOV A,#$20; MOV $F1,A */
  static const uint8_t code[] = { 0xE8, 0x10, 0xC4, 0xF1, 0xE8, 0x20, 0xC4, 0xF1 };
  uint32_t i;
  begin();
  superfriendo_core_spc700_init(&core);
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;
  for (i = 0; i < 4u; i++) superfriendo_core_spc700_port_write(&core, i, (uint8_t)(i + 1u));
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  check("ports-clear", core.in[0] == 0 && core.in[1] == 0, "bit 4 clears ports 0 and 1", core.in[0], 0);
  check("ports-clear", core.in[2] == 3 && core.in[3] == 4, "bit 4 leaves ports 2 and 3", core.in[2], 3);
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  check("ports-clear", core.in[2] == 0 && core.in[3] == 0, "bit 5 clears ports 2 and 3", core.in[2], 0);
  end("ports-clear");
}

static void run_nops(uint32_t n) {
  uint32_t i;
  for (i = 0; i < n; i++) superfriendo_core_spc700_step(&core);
}
static void nop_field(void) { memset(core.ram + 0x0200, 0x00, 0x1000); core.pc = 0x0200; }

static void t_timers(void) {
  static const uint8_t rd_ff[] = { 0xE5, 0xFF, 0x00 }; /* MOV A,!$00FF : the timer 2 output, which clears it */
  begin();
  superfriendo_core_spc700_init(&core);
  nop_field();
  core.ctl = 0x04; core.timer_target[2] = 3;
  run_nops(23); /* 46 cycles = 2 ticks of 16: stage 2, below the target */
  check("timers", core.timer_out[2] == 0, "timer 2 before the third tick", core.timer_out[2], 0);
  run_nops(1); /* 48 cycles = 3 ticks */
  check("timers", core.timer_out[2] == 1, "timer 2 output after target 3 reached", core.timer_out[2], 1);
#ifdef SUPERFRIENDO_APU_PLANT_FAILURE
  check("timers", core.timer_out[2] == 2, "planted wrong oracle", core.timer_out[2], 2);
#endif
  run_nops(24);
  check("timers", core.timer_out[2] == 2, "timer 2 output after a second period", core.timer_out[2], 2);
  /* reading $FF returns the output and clears it */
  put(0x0200, rd_ff, sizeof rd_ff);
  core.pc = 0x0200;
  superfriendo_core_spc700_step(&core);
  check("timers", core.a == 2, "the read returns the output", core.a, 2);
  check("timers", core.timer_out[2] == 0, "the read clears the output", core.timer_out[2], 0);

  /* timer 0: 128-cycle period, target 2 -> output 1 after 256 cycles = 128 NOPs */
  superfriendo_core_spc700_init(&core);
  nop_field();
  core.ctl = 0x01; core.timer_target[0] = 2;
  run_nops(127);
  check("timers", core.timer_out[0] == 0, "timer 0 one NOP early", core.timer_out[0], 0);
  run_nops(1);
  check("timers", core.timer_out[0] == 1, "timer 0 after 256 cycles", core.timer_out[0], 1);

  /* disabled timers do not count */
  superfriendo_core_spc700_init(&core);
  nop_field();
  core.timer_target[1] = 1;
  run_nops(300);
  check("timers", core.timer_out[1] == 0 && core.timer_stage[1] == 0, "a disabled timer stays at 0", core.timer_out[1], 0);

  /* target 0 means 256 ticks: timer 2, 256 ticks of 16 cycles = 4096 cycles = 2048 NOPs */
  superfriendo_core_spc700_init(&core);
  nop_field();
  core.ctl = 0x04; core.timer_target[2] = 0;
  run_nops(2047);
  check("timers", core.timer_out[2] == 0, "target 0 one NOP early", core.timer_out[2], 0);
  run_nops(1);
  check("timers", core.timer_out[2] == 1, "target 0 after 256 ticks", core.timer_out[2], 1);

  /* the output is 4 bits wide: target 1 on timer 2 counts once per 16 cycles = 8 NOPs; 16 counts wrap to 0 */
  superfriendo_core_spc700_init(&core);
  nop_field();
  core.ctl = 0x04; core.timer_target[2] = 1;
  run_nops(8 * 15);
  check("timers", core.timer_out[2] == 15, "timer 2 after 15 counts", core.timer_out[2], 15);
  run_nops(8);
  check("timers", core.timer_out[2] == 0, "timer 2 wraps at 16 counts", core.timer_out[2], 0);
  end("timers");
}

static void t_timer_enable_edge(void) {
  /* MOV A,#4; MOV $F1,A: a 0 to 1 transition of the enable bit restarts the counters */
  static const uint8_t code[] = { 0xE8, 0x04, 0xC4, 0xF1 };
  begin();
  superfriendo_core_spc700_init(&core);
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;
  core.timer_stage[2] = 5; core.timer_out[2] = 7;
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  check("timer-enable-edge", core.timer_stage[2] == 0 && core.timer_out[2] == 0, "enable edge clears stage and output", core.timer_stage[2], 0);
  core.timer_stage[2] = 5; core.timer_out[2] = 7;
  core.pc = 0x0200;
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  check("timer-enable-edge", core.timer_stage[2] == 5 && core.timer_out[2] == 7, "rewriting an already-set enable bit changes nothing", core.timer_stage[2], 5);
  end("timer-enable-edge");
}

static void t_rom_overlay(void) {
  /* MOV A,!$FFC0; MOV !$FFC0,A (with A=$55 loaded first below) */
  static const uint8_t read_rom[] = { 0xE5, 0xC0, 0xFF };
  static const uint8_t write_ram[] = { 0xE8, 0x55, 0xC5, 0xC0, 0xFF };
  static const uint8_t off[] = { 0xE8, 0x00, 0xC4, 0xF1 };
  begin();
  boot();
  put(0x0200, read_rom, sizeof read_rom);
  core.pc = 0x0200;
  superfriendo_core_spc700_step(&core);
  check("rom-overlay", core.a == 0xE8, "$FFC0 reads the boot ROM while enabled", core.a, 0xE8);
  put(0x0210, write_ram, sizeof write_ram);
  core.pc = 0x0210;
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  check("rom-overlay", core.ram[0xFFC0] == 0x55, "a write reaches the RAM beneath", core.ram[0xFFC0], 0x55);
  put(0x0200, read_rom, sizeof read_rom);
  core.pc = 0x0200;
  superfriendo_core_spc700_step(&core);
  check("rom-overlay", core.a == 0xE8, "the ROM still reads after the write", core.a, 0xE8);
  put(0x0220, off, sizeof off);
  core.pc = 0x0220;
  superfriendo_core_spc700_step(&core); superfriendo_core_spc700_step(&core);
  put(0x0200, read_rom, sizeof read_rom);
  core.pc = 0x0200;
  superfriendo_core_spc700_step(&core);
  check("rom-overlay", core.a == 0x55, "with CONTROL bit 7 clear $FFC0 reads the RAM", core.a, 0x55);
  end("rom-overlay");
}

static void t_dsp_register_passthrough(void) {
  /* MOV A,#$4C; MOV $F2,A; MOV A,#$12; MOV $F3,A; MOV A,$F3 ; then address $80 (write ignored) */
  static const uint8_t code[] = { 0xE8, 0x4C, 0xC4, 0xF2, 0xE8, 0x12, 0xC4, 0xF3, 0xE8, 0x00, 0xE4, 0xF3,
                                  0xE8, 0x80, 0xC4, 0xF2, 0xE8, 0x99, 0xC4, 0xF3 };
  uint32_t i;
  begin();
  superfriendo_core_spc700_init(&core);
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;
  for (i = 0; i < 6u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-register-passthrough", core.dsp_reg[0x4C] == 0x12, "$F3 writes the addressed register", core.dsp_reg[0x4C], 0x12);
  check("dsp-register-passthrough", core.a == 0x12, "$F3 reads it back", core.a, 0x12);
  for (i = 0; i < 4u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-register-passthrough", core.dsp_addr == 0x80, "$F2 holds the address", core.dsp_addr, 0x80);
  for (i = 0; i < 128u; i++) if (i != 0x4Cu) check("dsp-register-passthrough", core.dsp_reg[i] == 0, "an address with bit 7 set writes nothing", i, core.dsp_reg[i]);
  end("dsp-register-passthrough");
}

static void t_dsp_source_register_access(void) {
  /* Each MOV to $F3 is preceded by a fresh MOV to $F2. $00 is voice 0 VOLL; $01 is a distinct writable model byte. */
  static const uint8_t code[] = {
    0xE8, 0x00, 0xC4, 0xF2, /* select $00 */
    0xE8, 0x20, 0xC4, 0xF3, /* write $20 */
    0xE8, 0x01, 0xC4, 0xF2, /* select $01 */
    0xE8, 0xA5, 0xC4, 0xF3, /* write $A5 */
    0xE8, 0x00, 0xC4, 0xF2, /* reselect $00 before read */
    0xE4, 0xF3,             /* read $00 */
    0xE8, 0x01, 0xC4, 0xF2, /* reselect $01 before read */
    0xE4, 0xF3,             /* read $01 */
    0xE8, 0x80, 0xC4, 0xF2, /* high-bit address */
    0xE8, 0x99, 0xC4, 0xF3  /* ignored model write */
  };
  uint32_t i;
  long expected_voll = 0x20;
#ifdef SUPERFRIENDO_APU_PLANT_DSP_REGISTER_FAILURE
  expected_voll = 0x21;
#endif
  begin();
  superfriendo_core_spc700_init(&core);
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;

  for (i = 0; i < 2u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_addr == 0x00 && core.dsp_reg[0] == 0 && core.dsp_reg[1] == 0,
        "selecting $00 changes no register byte", core.dsp_addr, 0x00);
  for (i = 0; i < 2u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_reg[0] == 0x20 && core.dsp_reg[1] == 0,
        "write $20 targets $00 and preserves $01", core.dsp_reg[0], 0x20);

  for (i = 0; i < 2u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_addr == 0x01 && core.dsp_reg[0] == 0x20 && core.dsp_reg[1] == 0,
        "selecting $01 preserves both register bytes", core.dsp_addr, 0x01);
  for (i = 0; i < 2u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_reg[0] == 0x20 && core.dsp_reg[1] == 0xA5,
        "write $A5 targets $01 and preserves $00", core.dsp_reg[1], 0xA5);

  for (i = 0; i < 2u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_addr == 0x00 && core.dsp_reg[0] == 0x20 && core.dsp_reg[1] == 0xA5,
        "reselecting $00 preserves both register bytes", core.dsp_addr, 0x00);
  superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.a == expected_voll,
        "reselected $00 reads $20", core.a, expected_voll);

  for (i = 0; i < 2u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_addr == 0x01 && core.dsp_reg[0] == 0x20 && core.dsp_reg[1] == 0xA5,
        "reselecting $01 preserves both register bytes", core.dsp_addr, 0x01);
  superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.a == 0xA5, "reselected $01 reads $A5", core.a, 0xA5);

  for (i = 0; i < 4u; i++) superfriendo_core_spc700_step(&core);
  check("dsp-source-register-access", core.dsp_addr == 0x80, "high-bit $F2 selection is retained", core.dsp_addr, 0x80);
  for (i = 0; i < 128u; i++) {
    long expected = i == 0 ? 0x20 : (i == 1 ? 0xA5 : 0);
    check("dsp-source-register-access", core.dsp_reg[i] == (uint8_t)expected,
          "high-bit $F3 write changes no register", core.dsp_reg[i], expected);
  }
  end("dsp-source-register-access");
}

static void t_aram_map(void) {
  /* MOV A,#$77; MOV $F8,A; MOV $F9,A; MOV !$0100,A; MOV $F4,A */
  static const uint8_t code[] = { 0xE8, 0x77, 0xC4, 0xF8, 0xC4, 0xF9, 0xC5, 0x00, 0x01, 0xC4, 0xF4 };
  uint32_t i;
  begin();
  superfriendo_core_spc700_init(&core);
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;
  for (i = 0; i < 5u; i++) superfriendo_core_spc700_step(&core);
  check("aram-map", core.ram[0xF8] == 0x77 && core.ram[0xF9] == 0x77, "$F8 and $F9 are plain RAM", core.ram[0xF8], 0x77);
  check("aram-map", core.ram[0x0100] == 0x77, "$0100 is RAM", core.ram[0x0100], 0x77);
  check("aram-map", core.ram[0xF4] == 0, "a write to $F4 does not reach RAM", core.ram[0xF4], 0);
  check("aram-map", core.out[0] == 0x77, "a write to $F4 reaches the output latch", core.out[0], 0x77);
  /* flat mode: every address is plain RAM */
  superfriendo_core_spc700_init(&core);
  core.flat = 1;
  put(0x0200, code, sizeof code);
  core.pc = 0x0200;
  for (i = 0; i < 5u; i++) superfriendo_core_spc700_step(&core);
  check("aram-map", core.ram[0xF4] == 0x77 && core.out[0] == 0, "flat mode keeps the plain RAM map", core.ram[0xF4], 0x77);
  end("aram-map");
}

/* One instruction in flat mode: A, X, Y and PSW preset, `op` at $0300, one step. */
static void run_one(uint8_t op, uint8_t a, uint8_t x, uint8_t y, uint8_t psw) {
  superfriendo_core_spc700_init(&core);
  core.flat = 1;
  core.ram[0x0300] = op;
  core.pc = 0x0300;
  core.a = a; core.x = x; core.y = y; core.psw = psw;
  superfriendo_core_spc700_step(&core);
}

/* DIV YA,X (W1 gap closure; hand-derived from the documented operation). H = (Y & $F) >= (X & $F), V = Y >= X, N and Z
 * from A. If Y < 2X: A = YA / X, Y = YA % X (A is the low 8 bits of the quotient); else the overflow formula
 * A = 255 - (YA - X*512) / (256 - X), Y = X + (YA - X*512) % (256 - X). */
static void t_div_ya_x(void) {
  begin();
  /* Y:A = $0400, X = 5: 1024 = 204*5 + 4 -> A = $CC, Y = 4; 4 < 5 so V = 0 and H = (4 >= 5) = 0; N from $CC */
  run_one(0x9E, 0x00, 0x05, 0x04, 0x00);
  check("div-ya-x", core.a == 0xCC && core.y == 0x04 && core.psw == SUPERFRIENDO_SPC700_PSW_N, "Y just below X: no V", core.psw, SUPERFRIENDO_SPC700_PSW_N);
  /* Y:A = $0500, X = 5: 1280 = 256*5 -> A = 0 (quotient low byte), Y = 0; Y == X sets V; H = (5 >= 5) = 1; Z from A */
  run_one(0x9E, 0x00, 0x05, 0x05, 0x00);
  check("div-ya-x", core.a == 0x00 && core.y == 0x00 &&
        core.psw == (SUPERFRIENDO_SPC700_PSW_V | SUPERFRIENDO_SPC700_PSW_H | SUPERFRIENDO_SPC700_PSW_Z), "Y equal to X sets V", core.psw, 0x4A);
  /* Y:A = $9034, X = $20: Y >= 2X, overflow formula: YA - X*512 = $9034 - $4000 = 20532; 256 - X = 224;
     20532 = 91*224 + 148, so A = 255 - 91 = 164 = $A4 and Y = 32 + 148 = 180 = $B4; V = 1; H = (0 >= 0) = 1; N from $A4 */
  run_one(0x9E, 0x34, 0x20, 0x90, 0x00);
  check("div-ya-x", core.a == 0xA4 && core.y == 0xB4 &&
        core.psw == (SUPERFRIENDO_SPC700_PSW_V | SUPERFRIENDO_SPC700_PSW_H | SUPERFRIENDO_SPC700_PSW_N), "overflow formula", core.psw, 0xC8);
  /* Y:A = $4000, X = $20: Y == 2X is already the overflow branch: YA - X*512 = 0, so A = 255 - 0 = $FF and Y = 32 + 0 = $20;
     V = 1; H = (0 >= 0) = 1; N from $FF (the normal branch would give A = 512 & $FF = 0, Y = 0) */
  run_one(0x9E, 0x00, 0x20, 0x40, 0x00);
  check("div-ya-x", core.a == 0xFF && core.y == 0x20 &&
        core.psw == (SUPERFRIENDO_SPC700_PSW_V | SUPERFRIENDO_SPC700_PSW_H | SUPERFRIENDO_SPC700_PSW_N), "Y equal to 2X takes the overflow branch", core.psw, 0xC8);
  end("div-ya-x");
}

/* DAA and DAS at the decimal-adjust limits (W1 gap closure). DAA: if C or A > $99 then A += $60 and C = 1; then if H or
 * (A & $F) > 9 then A += 6. DAS: if !C or A > $99 then A -= $60 and C = 0; then if !H or (A & $F) > 9 then A -= 6.
 * N and Z from A; H is not changed. */
static void t_daa_das(void) {
  begin();
  /* DAA, A = $9A, C = 0, H = 0: $9A > $99 so A = $FA and C = 1; low nibble $A > 9 so A = $100 -> $00; Z set */
  run_one(0xDF, 0x9A, 0x00, 0x00, 0x00);
  check("daa-das", core.a == 0x00 && core.psw == (SUPERFRIENDO_SPC700_PSW_C | SUPERFRIENDO_SPC700_PSW_Z), "DAA $9A", core.a, 0x00);
  /* DAA, A = $99, C = 0, H = 0: neither adjust applies, A stays $99 (N set) */
  run_one(0xDF, 0x99, 0x00, 0x00, 0x00);
  check("daa-das", core.a == 0x99 && core.psw == SUPERFRIENDO_SPC700_PSW_N, "DAA $99 unchanged", core.a, 0x99);
  /* DAA, A = $0A, C = 0, H = 0: low nibble $A > 9 so A = $10; no carry */
  run_one(0xDF, 0x0A, 0x00, 0x00, 0x00);
  check("daa-das", core.a == 0x10 && core.psw == 0x00, "DAA low nibble $A", core.a, 0x10);
  /* DAA, A = $09, C = 0, H = 0: low nibble 9 is not > 9, A stays $09 */
  run_one(0xDF, 0x09, 0x00, 0x00, 0x00);
  check("daa-das", core.a == 0x09 && core.psw == 0x00, "DAA low nibble 9", core.a, 0x09);
  /* DAS, A = $9A, C = 1, H = 1: only A > $99 applies the first step: A = $3A, C = 0; second step: !H false but the low
     nibble $A > 9 so A = $34; H stays set, N and Z clear */
  run_one(0xBE, 0x9A, 0x00, 0x00, SUPERFRIENDO_SPC700_PSW_C | SUPERFRIENDO_SPC700_PSW_H);
  check("daa-das", core.a == 0x34 && core.psw == SUPERFRIENDO_SPC700_PSW_H, "DAS $9A", core.a, 0x34);
  /* DAS, A = $99, C = 1, H = 1: no adjustment, A stays $99 (N set), C and H stay set */
  run_one(0xBE, 0x99, 0x00, 0x00, SUPERFRIENDO_SPC700_PSW_C | SUPERFRIENDO_SPC700_PSW_H);
  check("daa-das", core.a == 0x99 && core.psw == (SUPERFRIENDO_SPC700_PSW_C | SUPERFRIENDO_SPC700_PSW_H | SUPERFRIENDO_SPC700_PSW_N), "DAS $99 unchanged", core.a, 0x99);
  end("daa-das");
}

int main(void) {
#ifdef SUPERFRIENDO_APU_TAP
  puts("TAP version 13");
#endif
  t_boot_signature();
  t_upload_and_execute();
  t_upload_two_blocks();
  t_upload_index_wrap();
  t_upload_to_page_zero();
  t_reentry_clears_page_zero();
  upload_first_byte("upload-first-byte-at-echo", 0);
  upload_first_byte("upload-first-byte-late-control", 20);
  t_ports_directions();
  t_ports_clear();
  t_timers();
  t_timer_enable_edge();
  t_rom_overlay();
  t_dsp_register_passthrough();
  t_dsp_source_register_access();
  t_aram_map();
  t_div_ya_x();
  t_daa_das();
#ifdef SUPERFRIENDO_APU_TAP
  printf("1..%u\n", tap_case);
  return failed ? 1 : 0;
#else
  if (failed) { printf("FAIL-REASON: apu.test-failed\n"); return 1; }
#endif
  return 0;
}
