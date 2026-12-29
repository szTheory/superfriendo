/*
 * superfriendo-ports - installed-consumer cases for CPU-visible register and port behaviour (Phase 80; STALL-02).
 *
 *   superfriendo-ports <case>
 *
 * Each case builds an original 32 KiB LoROM guest in memory (hand-encoded 65C816 in emulation mode, one
 * comment per instruction), runs it through the public facade on the s0-ntsc-lorom profile and asserts
 * what the guest left in low WRAM. Expected values come from register documentation, never from a run of
 * the core.
 *
 *   irq_v_only       $4200 = $20 (bit 5, V-IRQ): one timer IRQ per frame.
 *   irq_h_only       $4200 = $10 (bit 4, H-IRQ): one timer IRQ per line.
 *   irq_hv_control   $4200 = $30 (both): one timer IRQ per frame.
 *   nmi_late_enable                NMI enabled in V-blank with the $4210 flag unread: one entry at once.
 *   nmi_late_enable_acked_control  the flag read first: no entry until the next V-blank.
 *   rdnmi_clears_at_vblank_end     the unread flag reads clear after V-blank ends.
 *   rdnmi_read_in_vblank_control   in V-blank the flag reads set, and clear on the second read.
 *   rdnmi_version                  $4210 bits 3-0 read 2 (CPU version).
 *   irq_disable_ack                writing $00 to $4200 acknowledges a pending timer IRQ.
 *   irq_reenable_keeps_control     rewriting the same enables keeps it pending.
 *   joy2_reads_zero                $421A-$421F read 0 with nothing connected.
 *   joyser1_bits                   $4017 bits 4-2 read 1 and bits 1-0 read 0.
 *   dma_regs_readback              $43x0-$43x6 read back what was written; $430C stays open bus.
 *   muldiv_rddiv_multiply          a multiply leaves the multiplier in $4214 and 0 in $4215.
 *   pad1_report_control            $4218/$4219 and $4016 report the pad 1 input.
 *   muldiv_divide_control          quotient and remainder of a division.
 *   dma_run_control                a channel 0 transfer started by $420B delivers its bytes to WRAM.
 *   wrio_readback                  $4213 reads $FF at power-on, then the value written to $4201.
 *   wrio_latch_on_fall             $4201 bit 7 going 1 to 0 latches the V counter.
 *   wrio_gates_slhv                with $4201 bit 7 clear a $2137 read does not latch.
 *   slhv_every_read_latches        a second $2137 read with no $213F between latches again.
 *   slhv_first_read_control        a $2137 read latches the current V.
 *   wrio_no_fall_control           $4201 writes that keep or raise bit 7 do not latch.
 *   vram_read_prefetch             after setting the VRAM address the first word is read twice, and a $2118 write
 *                                  does not refill the read buffer.
 *   vram_first_read_control        the first word read after setting the address is the addressed word.
 *   upload_first_byte_at_once      a $00 first data byte sent as soon as the audio CPU echoes $CC is uploaded.
 *   upload_first_byte_late_control the same upload with the byte sent after a delay.
 *   cgram_low_byte_waits           a low byte written to $2122 with no high byte leaves the colour unchanged.
 *   cgram_word_lands_control       a colour written low byte then high byte reads back.
 *
 * Exit: 0 the case passed (prints PORTS-OK <case>); 1 an assertion failed (prints PORTS-FAIL <case>
 * detail); 2 usage, an unknown case or a setup failure.
 *
 * This is model-behaviour evidence, not a hardware-accuracy, timing or compatibility claim.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "superfriendo/superfriendo.h"

#define PORTS_ROM_BYTES 32768u
#define PORTS_SEED 0x0123456789abcdefull
/* ROM file offsets of the handlers; the bank 0 address is the offset + 0x8000. */
#define PORTS_IRQ_AT 0x0100u
#define PORTS_NMI_AT 0x0140u
/* Low WRAM (bank 0 addresses $0000-$003F) shared between the guest and this program. */
#define PORTS_WRAM_BYTES 0x40u
#define PORTS_IRQ_COUNT 0x10u /* 16-bit, little endian */
#define PORTS_DONE 0x3Fu
#define PORTS_DONE_MARK 0x5Au

typedef struct guest {
  uint8_t rom[PORTS_ROM_BYTES];
  uint32_t at;
} guest;

static guest g_guest;
static superfriendo_machine *g_machine;
static uint64_t g_frames;

static void *ports_alloc(void *ctx, uint32_t bytes) {
  (void)ctx;
  return malloc((size_t)bytes);
}

static void ports_free(void *ctx, void *ptr, uint32_t bytes) {
  (void)ctx;
  (void)bytes;
  free(ptr);
}

static void setup_failure(const char *what) {
  fprintf(stderr, "superfriendo-ports: %s\n", what);
  exit(2);
}

static void emit(guest *g, const uint8_t *code, size_t n) {
  if ((size_t)g->at + n > PORTS_IRQ_AT) setup_failure("guest code runs into the handlers");
  memcpy(g->rom + g->at, code, n);
  g->at += (uint32_t)n;
}

/* LDA #value ; STA reg */
static void store(guest *g, uint32_t reg, uint32_t value) {
  const uint8_t code[] = {0xA9u, (uint8_t)value, 0x8Du, (uint8_t)reg, (uint8_t)(reg >> 8)};
  emit(g, code, sizeof code);
}

/* STZ addr */
static void zero(guest *g, uint32_t addr) {
  const uint8_t code[] = {0x9Cu, (uint8_t)addr, (uint8_t)(addr >> 8)};
  emit(g, code, sizeof code);
}

/* LDA src ; STA dst */
static void copy(guest *g, uint32_t src, uint32_t dst) {
  const uint8_t code[] = {0xADu, (uint8_t)src, (uint8_t)(src >> 8), 0x8Du, (uint8_t)dst, (uint8_t)(dst >> 8)};
  emit(g, code, sizeof code);
}

/* Loops while the V-blank flag ($4212 bit 7) is set; polling $4212 leaves the $4210 and $4211 flags alone. */
static void spin_while_vblank(guest *g) {
  static const uint8_t code[] = {
      0xADu, 0x12u, 0x42u, /* LDA $4212 */
      0x30u, 0xFBu         /* BMI -5 */
  };
  emit(g, code, sizeof code);
}

/* Loops until the V-blank flag is set. */
static void spin_until_vblank(guest *g) {
  static const uint8_t code[] = {
      0xADu, 0x12u, 0x42u, /* LDA $4212 */
      0x10u, 0xFBu         /* BPL -5 */
  };
  emit(g, code, sizeof code);
}

/* The header, vectors, handlers and the common reset prologue. */
static void guest_begin(guest *g) {
  static const uint8_t title[21] = {'P', 'O', 'R', 'T', 'S', ' ', 'G', 'U', 'E', 'S', 'T',
                                    ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
  static const uint8_t irq[] = {
      0x48u,                /* PHA */
      0xADu, 0x11u, 0x42u,  /* LDA $4211    ; acknowledge the timer flag */
      0xEEu, 0x10u, 0x00u,  /* INC $0010    ; IRQ count, low byte */
      0xD0u, 0x03u,         /* BNE +3 */
      0xEEu, 0x11u, 0x00u,  /* INC $0011    ; IRQ count, high byte */
      0x68u,                /* PLA */
      0x40u                 /* RTI */
  };
  static const uint8_t nmi[] = {
      0xEEu, 0x20u, 0x00u,  /* INC $0020    ; NMI entry count; $4210 is left unread */
      0x40u                 /* RTI */
  };
  static const uint8_t reset[] = {
      0x78u,                /* SEI */
      0xA2u, 0xFFu,         /* LDX #$FF */
      0x9Au,                /* TXS          ; stack at $01FF */
      0x9Cu, 0x00u, 0x42u,  /* STZ $4200    ; no NMI, no timer IRQ, no auto-joypad */
      0x9Cu, 0x3Fu, 0x00u,  /* STZ $003F    ; done marker */
      0x9Cu, 0x10u, 0x00u,  /* STZ $0010    ; IRQ count, low byte */
      0x9Cu, 0x11u, 0x00u,  /* STZ $0011    ; IRQ count, high byte */
      0x9Cu, 0x20u, 0x00u   /* STZ $0020    ; NMI entry count */
  };
  memset(g->rom, 0, sizeof g->rom);
  memcpy(g->rom + 0x7FC0u, title, sizeof title);
  g->rom[0x7FD5u] = 0x20u; /* LoROM, slow */
  g->rom[0x7FD7u] = 5u;    /* 32 KiB */
  g->rom[0x7FD9u] = 1u;    /* NTSC region */
  memcpy(g->rom + PORTS_IRQ_AT, irq, sizeof irq);
  memcpy(g->rom + PORTS_NMI_AT, nmi, sizeof nmi);
  g->rom[0x7FFAu] = (uint8_t)PORTS_NMI_AT; /* emulation-mode NMI vector */
  g->rom[0x7FFBu] = (uint8_t)(0x80u + (PORTS_NMI_AT >> 8));
  g->rom[0x7FFCu] = 0x00u;                 /* reset vector $8000 */
  g->rom[0x7FFDu] = 0x80u;
  g->rom[0x7FFEu] = (uint8_t)PORTS_IRQ_AT; /* emulation-mode IRQ/BRK vector */
  g->rom[0x7FFFu] = (uint8_t)(0x80u + (PORTS_IRQ_AT >> 8));
  g->at = 0u;
  emit(g, reset, sizeof reset);
}

/* Mark completion, then loop in place. */
static void guest_finish(guest *g) {
  static const uint8_t loop[] = {
      0x80u, 0xFEu /* BRA self */
  };
  store(g, PORTS_DONE, PORTS_DONE_MARK); /* LDA #$5A ; STA $003F */
  emit(g, loop, sizeof loop);
}

static void load_guest(void) {
  const superfriendo_allocator alloc = {NULL, ports_alloc, ports_free};
  const char *refusal = NULL;
  if (superfriendo_create("s0-ntsc-lorom", &alloc, &g_machine, &refusal) != SUPERFRIENDO_OK) setup_failure("create failed");
  if (superfriendo_load(g_machine, g_guest.rom, PORTS_ROM_BYTES, PORTS_SEED, &refusal) != SUPERFRIENDO_OK)
    setup_failure(refusal != NULL ? refusal : "load failed");
  g_frames = 0u;
}

/* Advances until `frames` frames have completed; one call completes at most one frame. */
static void advance_to(uint64_t frames) {
  superfriendo_progress progress;
  uint64_t calls;
  for (calls = 0u; g_frames < frames; calls++) {
    if (calls > frames + 4u) setup_failure("frames stopped advancing");
    if (superfriendo_advance(g_machine, SUPERFRIENDO_S0_MAX_ADVANCE, &progress) != SUPERFRIENDO_OK)
      setup_failure("advance failed");
    g_frames = progress.frames;
  }
}

static void read_low_wram(uint8_t *w) {
  if (superfriendo_read_wram(g_machine, 0u, w, PORTS_WRAM_BYTES) != SUPERFRIENDO_OK) setup_failure("WRAM read failed");
}

static uint32_t irq_count(const uint8_t *w) {
  return (uint32_t)w[PORTS_IRQ_COUNT] | ((uint32_t)w[PORTS_IRQ_COUNT + 1u] << 8);
}

static void unload_guest(void) {
  if (superfriendo_destroy(&g_machine) != SUPERFRIENDO_OK) setup_failure("destroy failed");
}

/* Counts timer IRQs over three whole frames, HTIME = 40 and VTIME = 100, with the given $4200 value. The window is three
 * frames of 262 lines and both of its edges are far from a match, so the count is exact: 786 with one match per line,
 * 3 with one per frame. */
static int timer_case(const char *name, uint32_t enable, uint32_t expected) {
  uint8_t w[PORTS_WRAM_BYTES];
  uint32_t first;
  uint32_t count;
  static const uint8_t cli[] = {
      0x58u /* CLI */
  };
  guest_begin(&g_guest);
  store(&g_guest, 0x4207u, 40u);  /* HTIME low */
  zero(&g_guest, 0x4208u);        /* HTIME high */
  store(&g_guest, 0x4209u, 100u); /* VTIME low */
  zero(&g_guest, 0x420Au);        /* VTIME high */
  store(&g_guest, 0x4200u, enable);
  emit(&g_guest, cli, sizeof cli);
  guest_finish(&g_guest);
  load_guest();
  advance_to(2u); /* the reset code has run: at least one whole frame lies behind */
  read_low_wram(w);
  first = irq_count(w);
  advance_to(5u);
  read_low_wram(w);
  count = (irq_count(w) - first) & 0xFFFFu;
  unload_guest();
  if (w[PORTS_DONE] != PORTS_DONE_MARK) {
    printf("PORTS-FAIL %s the guest did not finish its setup\n", name);
    return 1;
  }
  if (count != expected) {
    printf("PORTS-FAIL %s timer IRQs in 3 frames=%u, expected %u\n", name, (unsigned)count, (unsigned)expected);
    return 1;
  }
  printf("PORTS-OK %s\n", name);
  return 0;
}

/* Runs a guest that reports once and then stops changing; returns 0 when it never reached its end. */
static int run_to_done(const char *name, uint8_t *w) {
  load_guest();
  advance_to(8u);
  read_low_wram(w);
  unload_guest();
  if (w[PORTS_DONE] == PORTS_DONE_MARK) return 1;
  printf("PORTS-FAIL %s the guest did not finish\n", name);
  return 0;
}

static int passed(const char *name) {
  printf("PORTS-OK %s\n", name);
  return 0;
}

/* NMI is enabled just after V-blank starts, with the handler count taken before and after the next V-blank.
 * `first_read` is $4210, which acknowledges the flag, or $4212, which does not. */
static int late_enable_case(const char *name, uint32_t first_read, uint32_t before, uint32_t after) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest);      /* the RDNMI flag is now set and unread */
  copy(&g_guest, first_read, 0x32u);
  store(&g_guest, 0x4200u, 0x80u);  /* bit 7 goes 0 to 1 */
  store(&g_guest, 0x4200u, 0x80u);  /* rewrite: bit 7 does not transition */
  spin_while_vblank(&g_guest);
  copy(&g_guest, 0x20u, 0x30u);     /* entries before the next V-blank */
  spin_until_vblank(&g_guest);
  spin_while_vblank(&g_guest);
  copy(&g_guest, 0x20u, 0x31u);     /* entries after one more V-blank */
  zero(&g_guest, 0x4200u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x32u] & 0x80u) == 0u || w[0x30u] != before || w[0x31u] != after) {
    printf("PORTS-FAIL %s first read=%02x, NMI entries before/after the next V-blank=%u/%u, expected bit 7 and %u/%u\n",
           name, (unsigned)w[0x32u], (unsigned)w[0x30u], (unsigned)w[0x31u], (unsigned)before, (unsigned)after);
    return 1;
  }
  return passed(name);
}

/* The flag is never read inside V-blank and is read after it ends. */
static int rdnmi_clears_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest); /* V-blank starts; the flag is set */
  spin_while_vblank(&g_guest); /* V-blank ends */
  copy(&g_guest, 0x4210u, 0x30u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x80u) != 0u) {
    printf("PORTS-FAIL %s $4210 after V-blank=%02x, expected bit 7 clear\n", name, (unsigned)w[0x30u]);
    return 1;
  }
  return passed(name);
}

/* Two reads inside V-blank: set, then clear. */
static int rdnmi_in_vblank_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest);
  copy(&g_guest, 0x4210u, 0x30u);
  copy(&g_guest, 0x4210u, 0x31u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x80u) == 0u || (w[0x31u] & 0x80u) != 0u) {
    printf("PORTS-FAIL %s $4210 reads in V-blank=%02x/%02x, expected bit 7 set then clear\n", name,
           (unsigned)w[0x30u], (unsigned)w[0x31u]);
    return 1;
  }
  return passed(name);
}

/* The read is absolute long with bank $00, so the last byte on the bus is $00 and bits 3-0 can only come from
 * the register. (An absolute $4210 read leaves $42 on the bus, whose low four bits are also 2.) */
static int rdnmi_version_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  static const uint8_t read[] = {
      0xAFu, 0x10u, 0x42u, 0x00u, /* LDA $004210 */
      0x8Du, 0x30u, 0x00u         /* STA $0030 */
  };
  guest_begin(&g_guest);
  emit(&g_guest, read, sizeof read);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x0Fu) != 2u) {
    printf("PORTS-FAIL %s $4210=%02x, expected 2 in bits 3-0\n", name, (unsigned)w[0x30u]);
    return 1;
  }
  return passed(name);
}

/* With I set, the V-timer flag is left pending (line 100 passes while the guest waits for line 224), then
 * `again` is written to $4200: first before reading $4211, then before CLI. $00 disables both timer IRQs;
 * $30 rewrites the enables that are already set. */
static int irq_disable_case(const char *name, uint32_t again, uint32_t flag, uint32_t entries) {
  uint8_t w[PORTS_WRAM_BYTES];
  static const uint8_t window[] = {
      0x58u, /* CLI */
      0xEAu, /* NOP          ; a still asserted IRQ enters here */
      0xEAu, /* NOP */
      0x78u  /* SEI */
  };
  guest_begin(&g_guest);
  store(&g_guest, 0x4207u, 40u);  /* HTIME low */
  zero(&g_guest, 0x4208u);        /* HTIME high */
  store(&g_guest, 0x4209u, 100u); /* VTIME low */
  zero(&g_guest, 0x420Au);        /* VTIME high */
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest);
  store(&g_guest, 0x4200u, 0x30u); /* the next match is line 100 of the next frame */
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest);
  store(&g_guest, 0x4200u, again);
  copy(&g_guest, 0x4211u, 0x30u);
  store(&g_guest, 0x4200u, 0x30u);
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest);
  store(&g_guest, 0x4200u, again);
  emit(&g_guest, window, sizeof window);
  copy(&g_guest, PORTS_IRQ_COUNT, 0x31u);
  zero(&g_guest, 0x4200u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x80u) != flag || w[0x31u] != entries) {
    printf("PORTS-FAIL %s $4211=%02x, IRQ entries after CLI=%u, expected bit 7=%u and %u\n", name, (unsigned)w[0x30u],
           (unsigned)w[0x31u], (unsigned)(flag >> 7), (unsigned)entries);
    return 1;
  }
  return passed(name);
}

/* Reads $421A-$421F, the auto-joypad registers of the pads that are not connected. */
static int joy2_zero_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  uint32_t i;
  guest_begin(&g_guest);
  for (i = 0u; i < 6u; i++) copy(&g_guest, 0x421Au + i, 0x30u + i);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  for (i = 0u; i < 6u; i++) {
    if (w[0x30u + i] != 0u) {
      printf("PORTS-FAIL %s $%04x=%02x, expected 00\n", name, (unsigned)(0x421Au + i), (unsigned)w[0x30u + i]);
      return 1;
    }
  }
  return passed(name);
}

/* $4017 bits 4-2 read 1; bits 1-0 are the second port's data lines, 0 with no pad. Bits 7-5 are not asserted. */
static int joyser1_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  copy(&g_guest, 0x4017u, 0x30u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x1Fu) != 0x1Cu) {
    printf("PORTS-FAIL %s $4017 AND $1F=%02x, expected 1c\n", name, (unsigned)(w[0x30u] & 0x1Fu));
    return 1;
  }
  return passed(name);
}

/* Channel 0 and channel 7 registers 0-6 are written and read back. $430C is in the unused region and reads as
 * open bus, which after an absolute read of $43xx is the address high byte $43. */
static int dma_regs_case(const char *name) {
  static const uint8_t values[14] = {0x11u, 0x22u, 0x33u, 0x55u, 0x66u, 0x77u, 0x88u,
                                     0x9Au, 0xABu, 0xBCu, 0xCDu, 0xDEu, 0xEFu, 0xF1u};
  uint8_t w[PORTS_WRAM_BYTES];
  uint32_t i;
  guest_begin(&g_guest);
  for (i = 0u; i < 14u; i++) store(&g_guest, (i < 7u ? 0x4300u : 0x4370u) + i % 7u, values[i]);
  for (i = 0u; i < 14u; i++) copy(&g_guest, (i < 7u ? 0x4300u : 0x4370u) + i % 7u, 0x30u + i);
  copy(&g_guest, 0x430Cu, 0x3Eu);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  for (i = 0u; i < 14u; i++) {
    if (w[0x30u + i] != values[i]) {
      printf("PORTS-FAIL %s $%04x=%02x, expected %02x\n", name, (unsigned)((i < 7u ? 0x4300u : 0x4370u) + i % 7u),
             (unsigned)w[0x30u + i], (unsigned)values[i]);
      return 1;
    }
  }
  if (w[0x3Eu] != 0x43u) {
    printf("PORTS-FAIL %s $430C=%02x, expected open bus 43\n", name, (unsigned)w[0x3Eu]);
    return 1;
  }
  return passed(name);
}

/* Compares $4214-$4217, copied to $0030-$0033, with the expected four bytes. */
static int muldiv_report(const char *name, const uint8_t *expected) {
  uint8_t w[PORTS_WRAM_BYTES];
  if (!run_to_done(name, w)) return 1;
  if (memcmp(w + 0x30u, expected, 4u) != 0) {
    printf("PORTS-FAIL %s $4214-$4217=%02x %02x %02x %02x, expected %02x %02x %02x %02x\n", name, (unsigned)w[0x30u],
           (unsigned)w[0x31u], (unsigned)w[0x32u], (unsigned)w[0x33u], (unsigned)expected[0], (unsigned)expected[1],
           (unsigned)expected[2], (unsigned)expected[3]);
    return 1;
  }
  return passed(name);
}

static void copy_results(guest *g) {
  uint32_t i;
  for (i = 0u; i < 4u; i++) copy(g, 0x4214u + i, 0x30u + i);
}

/* A division first leaves $FFFF in the quotient, so both bytes of $4214/$4215 must change: after 7 * 13 the
 * quotient registers hold the multiplier and 0, and the product is $005B. */
static int muldiv_multiply_case(const char *name) {
  static const uint8_t expected[4] = {13u, 0u, 0x5Bu, 0u};
  guest_begin(&g_guest);
  store(&g_guest, 0x4204u, 0xFFu);
  store(&g_guest, 0x4205u, 0xFFu);
  store(&g_guest, 0x4206u, 1u);
  store(&g_guest, 0x4202u, 7u);
  store(&g_guest, 0x4203u, 13u);
  copy_results(&g_guest);
  guest_finish(&g_guest);
  return muldiv_report(name, expected);
}

/* 1000 / 7 = 142 remainder 6. */
static int muldiv_divide_case(const char *name) {
  static const uint8_t expected[4] = {0x8Eu, 0u, 6u, 0u};
  guest_begin(&g_guest);
  store(&g_guest, 0x4204u, 0xE8u);
  store(&g_guest, 0x4205u, 0x03u);
  store(&g_guest, 0x4206u, 7u);
  copy_results(&g_guest);
  guest_finish(&g_guest);
  return muldiv_report(name, expected);
}

/* Pad 1 holds B, Select, Up, A and R (host bits 0, 2, 4, 8, 11). The auto-read registers and sixteen serial
 * reads of $4016, shifted in most significant bit first, both give $A8 (B..Right) and $90 (A, X, L, R, 0000). */
static int pad1_report_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  uint32_t i;
  guest_begin(&g_guest);
  store(&g_guest, 0x4200u, 0x01u); /* auto-joypad read */
  spin_while_vblank(&g_guest);
  spin_until_vblank(&g_guest);
  spin_while_vblank(&g_guest);     /* that V-blank's auto read has finished */
  copy(&g_guest, 0x4219u, 0x30u);
  copy(&g_guest, 0x4218u, 0x31u);
  store(&g_guest, 0x4016u, 1u);
  store(&g_guest, 0x4016u, 0u);
  for (i = 0u; i < 16u; i++) {
    const uint8_t shift[] = {
        0xADu, 0x16u, 0x40u,                        /* LDA $4016 */
        0x4Au,                                      /* LSR A        ; data bit into carry */
        0x2Eu, (uint8_t)(0x32u + i / 8u), 0x00u     /* ROL $0032 or $0033 */
    };
    emit(&g_guest, shift, sizeof shift);
  }
  guest_finish(&g_guest);
  load_guest();
  if (superfriendo_set_input(g_machine, 0u, 0x0915u, 0u) != SUPERFRIENDO_OK) setup_failure("set_input failed");
  advance_to(8u);
  read_low_wram(w);
  unload_guest();
  if (w[PORTS_DONE] != PORTS_DONE_MARK) {
    printf("PORTS-FAIL %s the guest did not finish\n", name);
    return 1;
  }
  if (w[0x30u] != 0xA8u || w[0x31u] != 0x90u || w[0x32u] != 0xA8u || w[0x33u] != 0x90u) {
    printf("PORTS-FAIL %s $4219 $4218=%02x %02x, $4016 serial=%02x %02x, expected a8 90 twice\n", name,
           (unsigned)w[0x30u], (unsigned)w[0x31u], (unsigned)w[0x32u], (unsigned)w[0x33u]);
    return 1;
  }
  return passed(name);
}

/* Channel 0, A to B, one byte per unit: four ROM bytes through the WRAM port $2180 to $0030. */
static int dma_run_case(const char *name) {
  static const uint8_t source[4] = {0xC1u, 0x5Eu, 0x27u, 0x9Bu};
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  memcpy(g_guest.rom + 0x0200u, source, sizeof source); /* bank 0 address $8200 */
  store(&g_guest, 0x2181u, 0x30u);
  store(&g_guest, 0x2182u, 0x00u);
  store(&g_guest, 0x2183u, 0x00u);
  store(&g_guest, 0x4300u, 0x00u);
  store(&g_guest, 0x4301u, 0x80u);
  store(&g_guest, 0x4302u, 0x00u);
  store(&g_guest, 0x4303u, 0x82u);
  store(&g_guest, 0x4304u, 0x00u);
  store(&g_guest, 0x4305u, 4u);
  store(&g_guest, 0x4306u, 0x00u);
  store(&g_guest, 0x420Bu, 0x01u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (memcmp(w + 0x30u, source, sizeof source) != 0) {
    printf("PORTS-FAIL %s WRAM $30-$33=%02x %02x %02x %02x, expected c1 5e 27 9b\n", name, (unsigned)w[0x30u],
           (unsigned)w[0x31u], (unsigned)w[0x32u], (unsigned)w[0x33u]);
    return 1;
  }
  return passed(name);
}

/* ---- $4201/$4213 and the H/V latch ---- */

/* Waits for the V-timer IRQ of `line`, so the code that follows runs on that line, then disables the IRQ again. */
static void wait_line(guest *g, uint32_t line) {
  static const uint8_t wait[] = {
      0x58u,               /* CLI */
      0xADu, 0x10u, 0x00u, /* LDA $0010    ; IRQ count */
      0xF0u, 0xFBu,        /* BEQ -5 */
      0x78u                /* SEI */
  };
  store(g, 0x4209u, line); /* VTIME low */
  zero(g, 0x420Au);        /* VTIME high */
  zero(g, PORTS_IRQ_COUNT);
  store(g, 0x4200u, 0x20u); /* V-timer IRQ only */
  emit(g, wait, sizeof wait);
  zero(g, 0x4200u);
}

/* $4213 reads the $4201 latch: nothing outside the console drives the port in this model. */
static int wrio_readback_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  copy(&g_guest, 0x4213u, 0x30u);
  store(&g_guest, 0x4201u, 0x5Au);
  copy(&g_guest, 0x4213u, 0x31u);
  store(&g_guest, 0x4201u, 0xA5u);
  copy(&g_guest, 0x4213u, 0x32u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (w[0x30u] != 0xFFu || w[0x31u] != 0x5Au || w[0x32u] != 0xA5u) {
    printf("PORTS-FAIL %s $4213=%02x %02x %02x, expected ff 5a a5\n", name, (unsigned)w[0x30u], (unsigned)w[0x31u],
           (unsigned)w[0x32u]);
    return 1;
  }
  return passed(name);
}

/* $213D's first read is the low byte of the latched V; $213F bit 6 is the counter-latch flag. */
static int latched_v_case(const char *name, const uint8_t *latch, size_t n, uint32_t line) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  wait_line(&g_guest, 100u);
  emit(&g_guest, latch, n);
  copy(&g_guest, 0x213Du, 0x30u);
  copy(&g_guest, 0x213Fu, 0x31u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (w[0x30u] != line || (w[0x31u] & 0x40u) == 0u) {
    printf("PORTS-FAIL %s $213D=%02x $213F=%02x, expected V=%02x with bit 6 set\n", name, (unsigned)w[0x30u],
           (unsigned)w[0x31u], (unsigned)line);
    return 1;
  }
  return passed(name);
}

static int wrio_latch_on_fall_case(const char *name) {
  static const uint8_t fall[] = {
      0xA9u, 0x7Fu,       /* LDA #$7F */
      0x8Du, 0x01u, 0x42u /* STA $4201    ; bit 7 goes 1 to 0 */
  };
  return latched_v_case(name, fall, sizeof fall, 100u);
}

static int slhv_first_read_case(const char *name) {
  static const uint8_t read[] = {
      0xADu, 0x37u, 0x21u /* LDA $2137 */
  };
  return latched_v_case(name, read, sizeof read, 100u);
}

/* Reads $2137 on line 100 and again on line 150, with no $213F read in between. */
static int slhv_every_read_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  wait_line(&g_guest, 100u);
  copy(&g_guest, 0x2137u, 0x3Eu);
  wait_line(&g_guest, 150u);
  copy(&g_guest, 0x2137u, 0x3Eu);
  copy(&g_guest, 0x213Du, 0x30u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (w[0x30u] != 150u) {
    printf("PORTS-FAIL %s $213D=%02x, expected the second latch V=96\n", name, (unsigned)w[0x30u]);
    return 1;
  }
  return passed(name);
}

/* The fall to $7F latches by itself, so $213F is read first to clear the flag. Raising bit 7 again opens the gate. */
static int wrio_gates_slhv_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  store(&g_guest, 0x4201u, 0x7Fu);
  copy(&g_guest, 0x213Fu, 0x3Eu);
  copy(&g_guest, 0x2137u, 0x3Eu);
  copy(&g_guest, 0x213Fu, 0x30u);
  store(&g_guest, 0x4201u, 0xFFu);
  copy(&g_guest, 0x2137u, 0x3Eu);
  copy(&g_guest, 0x213Fu, 0x31u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x40u) != 0u || (w[0x31u] & 0x40u) == 0u) {
    printf("PORTS-FAIL %s $213F after $2137 with bit 7 clear/set=%02x/%02x, expected bit 6 clear then set\n", name,
           (unsigned)w[0x30u], (unsigned)w[0x31u]);
    return 1;
  }
  return passed(name);
}

/* Writes that keep bit 7 set latch nothing; neither does raising it after a fall whose flag was cleared. */
static int wrio_no_fall_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  store(&g_guest, 0x4201u, 0x80u);
  store(&g_guest, 0x4201u, 0xFFu);
  copy(&g_guest, 0x213Fu, 0x30u);
  store(&g_guest, 0x4201u, 0x7Fu);
  copy(&g_guest, 0x213Fu, 0x3Eu);
  store(&g_guest, 0x4201u, 0xFFu);
  copy(&g_guest, 0x213Fu, 0x31u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if ((w[0x30u] & 0x40u) != 0u || (w[0x31u] & 0x40u) != 0u) {
    printf("PORTS-FAIL %s $213F=%02x/%02x, expected bit 6 clear both times\n", name, (unsigned)w[0x30u],
           (unsigned)w[0x31u]);
    return 1;
  }
  return passed(name);
}

/* ---- the VRAM read buffer ---- */

/* Forced blank, VMAIN = $80 (one word after a $2119 write or a $213A read), three words at $1000, address back to $1000. */
static void vram_three_words(guest *g) {
  static const uint8_t bytes[6] = {0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u};
  uint32_t i;
  store(g, 0x2100u, 0x80u);
  store(g, 0x2115u, 0x80u);
  zero(g, 0x2116u);
  store(g, 0x2117u, 0x10u);
  for (i = 0u; i < 6u; i++) store(g, 0x2118u + (i & 1u), bytes[i]);
  zero(g, 0x2116u);
  store(g, 0x2117u, 0x10u);
}

static int vram_read_prefetch_case(const char *name) {
  static const uint8_t expected[7] = {0x11u, 0x22u, 0x11u, 0x22u, 0x33u, 0x44u, 0x11u};
  uint8_t w[PORTS_WRAM_BYTES];
  uint32_t i;
  guest_begin(&g_guest);
  vram_three_words(&g_guest);
  for (i = 0u; i < 6u; i++) copy(&g_guest, 0x2139u + (i & 1u), 0x30u + i);
  zero(&g_guest, 0x2116u);
  store(&g_guest, 0x2117u, 0x10u);
  store(&g_guest, 0x2118u, 0x77u); /* the low byte only: no increment, and the buffered $11 stays */
  copy(&g_guest, 0x2139u, 0x36u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (memcmp(&w[0x30u], expected, sizeof expected) != 0) {
    printf("PORTS-FAIL %s reads=%02x%02x %02x%02x %02x%02x after-write=%02x, expected 1122 1122 3344 after-write=11\n",
           name, (unsigned)w[0x30u], (unsigned)w[0x31u], (unsigned)w[0x32u], (unsigned)w[0x33u], (unsigned)w[0x34u],
           (unsigned)w[0x35u], (unsigned)w[0x36u]);
    return 1;
  }
  return passed(name);
}

static int vram_first_read_case(const char *name) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  vram_three_words(&g_guest);
  copy(&g_guest, 0x2139u, 0x30u);
  copy(&g_guest, 0x213Au, 0x31u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (w[0x30u] != 0x11u || w[0x31u] != 0x22u) {
    printf("PORTS-FAIL %s first word=%02x%02x, expected 1122\n", name, (unsigned)w[0x30u], (unsigned)w[0x31u]);
    return 1;
  }
  return passed(name);
}

/* Loops until APU port $2140 + `port` reads `value`. */
static void wait_port(guest *g, uint32_t port, uint32_t value) {
  const uint8_t code[] = {
      0xADu, (uint8_t)(0x40u + port), 0x21u, /* LDA $214n */
      0xC9u, (uint8_t)value,                 /* CMP #value */
      0xD0u, 0xF9u                           /* BNE -7 */
  };
  emit(g, code, sizeof code);
}

/* The documented upload of a six-byte audio program whose first byte is $00 (NOP), then its execution. The main CPU
 * may write port 1 as soon as it sees the echo of $CC, so it writes the first data byte at once, or after a delay.
 * The program writes $5A to port 2. WRAM $30-$32 record the header echo, the echo of index 0 and that reply. */
static int upload_first_byte_case(const char *name, int late) {
  static const uint8_t program[6] = {
      0x00u,               /* NOP */
      0x8Fu, 0x5Au, 0xF6u, /* MOV $F6,#$5A  ; reply on port 2 */
      0x2Fu, 0xFEu         /* BRA self */
  };
  static const uint8_t delay[] = {
      0xA2u, 0x00u, /* LDX #0 */
      0xCAu,        /* DEX */
      0xD0u, 0xFDu  /* BNE -3       ; 256 turns, far longer than the boot routine's header handling */
  };
  uint8_t w[PORTS_WRAM_BYTES];
  uint32_t i;
  guest_begin(&g_guest);
  zero(&g_guest, 0x0030u);
  zero(&g_guest, 0x0031u);
  zero(&g_guest, 0x0032u);
  wait_port(&g_guest, 0u, 0xAAu);          /* ready */
  zero(&g_guest, 0x2142u);                 /* destination $0200 */
  store(&g_guest, 0x2143u, 0x02u);
  store(&g_guest, 0x2141u, 0x01u);         /* transfer */
  store(&g_guest, 0x2140u, 0xCCu);
  wait_port(&g_guest, 0u, 0xCCu);
  if (late) emit(&g_guest, delay, sizeof delay);
  for (i = 0u; i < sizeof program; i++) {
    store(&g_guest, 0x2141u, program[i]); /* data */
    store(&g_guest, 0x2140u, i);          /* index */
    wait_port(&g_guest, 0u, i);
    if (i == 0u) {
      store(&g_guest, 0x0030u, 1u);
      store(&g_guest, 0x0031u, 1u);
    }
  }
  zero(&g_guest, 0x2142u);                 /* entry $0200 */
  store(&g_guest, 0x2143u, 0x02u);
  zero(&g_guest, 0x2141u);                 /* execute */
  store(&g_guest, 0x2140u, sizeof program + 1u);
  wait_port(&g_guest, 2u, 0x5Au);
  store(&g_guest, 0x0032u, 1u);
  guest_finish(&g_guest);
  load_guest();
  advance_to(8u);
  read_low_wram(w);
  unload_guest();
  if (w[PORTS_DONE] != PORTS_DONE_MARK || w[0x30u] != 1u || w[0x31u] != 1u || w[0x32u] != 1u) {
    printf("PORTS-FAIL %s first-byte-echo=%u program-reply=%u done=%02x, expected 1 1 5a\n", name,
           (unsigned)(w[0x31u] == 1u), (unsigned)(w[0x32u] == 1u), (unsigned)w[PORTS_DONE]);
    return 1;
  }
  return passed(name);
}

/* CG data is written low byte then high byte, and the word reaches CGRAM with the second byte. Colour $10 is set
 * to $1234; with `lone` one more low byte is then written at the same address, and the colour is read back. */
static int cgram_case(const char *name, int lone) {
  uint8_t w[PORTS_WRAM_BYTES];
  guest_begin(&g_guest);
  store(&g_guest, 0x2100u, 0x80u); /* forced blank */
  store(&g_guest, 0x2121u, 0x10u);
  store(&g_guest, 0x2122u, 0x34u); /* low */
  store(&g_guest, 0x2122u, 0x12u); /* high */
  if (lone) {
    store(&g_guest, 0x2121u, 0x10u);
    store(&g_guest, 0x2122u, 0x56u); /* low, no high */
  }
  store(&g_guest, 0x2121u, 0x10u); /* back to the low byte of colour $10 */
  copy(&g_guest, 0x213Bu, 0x30u);
  copy(&g_guest, 0x213Bu, 0x31u);
  guest_finish(&g_guest);
  if (!run_to_done(name, w)) return 1;
  if (w[0x30u] != 0x34u || (w[0x31u] & 0x7Fu) != 0x12u) { /* bit 7 of the high byte is open bus */
    printf("PORTS-FAIL %s colour=%02x%02x, expected 1234\n", name, (unsigned)(w[0x31u] & 0x7Fu), (unsigned)w[0x30u]);
    return 1;
  }
  return passed(name);
}

int main(int argc, char **argv) {
  const char *name;
  if (argc != 2) {
    fprintf(stderr, "usage: superfriendo-ports <case>\n");
    return 2;
  }
  name = argv[1];
  if (strcmp(name, "irq_v_only") == 0) return timer_case(name, 0x20u, 3u);
  if (strcmp(name, "irq_h_only") == 0) return timer_case(name, 0x10u, 786u);
  if (strcmp(name, "irq_hv_control") == 0) return timer_case(name, 0x30u, 3u);
  if (strcmp(name, "nmi_late_enable") == 0) return late_enable_case(name, 0x4212u, 1u, 2u);
  if (strcmp(name, "nmi_late_enable_acked_control") == 0) return late_enable_case(name, 0x4210u, 0u, 1u);
  if (strcmp(name, "rdnmi_clears_at_vblank_end") == 0) return rdnmi_clears_case(name);
  if (strcmp(name, "rdnmi_read_in_vblank_control") == 0) return rdnmi_in_vblank_case(name);
  if (strcmp(name, "rdnmi_version") == 0) return rdnmi_version_case(name);
  if (strcmp(name, "irq_disable_ack") == 0) return irq_disable_case(name, 0x00u, 0x00u, 0u);
  if (strcmp(name, "irq_reenable_keeps_control") == 0) return irq_disable_case(name, 0x30u, 0x80u, 1u);
  if (strcmp(name, "joy2_reads_zero") == 0) return joy2_zero_case(name);
  if (strcmp(name, "joyser1_bits") == 0) return joyser1_case(name);
  if (strcmp(name, "dma_regs_readback") == 0) return dma_regs_case(name);
  if (strcmp(name, "muldiv_rddiv_multiply") == 0) return muldiv_multiply_case(name);
  if (strcmp(name, "pad1_report_control") == 0) return pad1_report_case(name);
  if (strcmp(name, "muldiv_divide_control") == 0) return muldiv_divide_case(name);
  if (strcmp(name, "dma_run_control") == 0) return dma_run_case(name);
  if (strcmp(name, "wrio_readback") == 0) return wrio_readback_case(name);
  if (strcmp(name, "wrio_latch_on_fall") == 0) return wrio_latch_on_fall_case(name);
  if (strcmp(name, "wrio_gates_slhv") == 0) return wrio_gates_slhv_case(name);
  if (strcmp(name, "slhv_every_read_latches") == 0) return slhv_every_read_case(name);
  if (strcmp(name, "slhv_first_read_control") == 0) return slhv_first_read_case(name);
  if (strcmp(name, "wrio_no_fall_control") == 0) return wrio_no_fall_case(name);
  if (strcmp(name, "vram_read_prefetch") == 0) return vram_read_prefetch_case(name);
  if (strcmp(name, "vram_first_read_control") == 0) return vram_first_read_case(name);
  if (strcmp(name, "upload_first_byte_at_once") == 0) return upload_first_byte_case(name, 0);
  if (strcmp(name, "upload_first_byte_late_control") == 0) return upload_first_byte_case(name, 1);
  if (strcmp(name, "cgram_low_byte_waits") == 0) return cgram_case(name, 1);
  if (strcmp(name, "cgram_word_lands_control") == 0) return cgram_case(name, 0);
  fprintf(stderr, "superfriendo-ports: unknown case %s\n", name);
  return 2;
}
