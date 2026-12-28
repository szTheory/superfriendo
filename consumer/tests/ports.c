/*
 * superfriendo-ports - installed-consumer cases for CPU-visible register behaviour (Phase 80; STALL-02).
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

/* Counts timer IRQs over three whole frames, HTIME = 40 and VTIME = 100, with the given $4200 value. */
static int timer_case(const char *name, uint32_t enable, uint32_t least, uint32_t most) {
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
  if (count < least || count > most) {
    printf("PORTS-FAIL %s timer IRQs in 3 frames=%u, expected %u..%u\n", name, (unsigned)count, (unsigned)least,
           (unsigned)most);
    return 1;
  }
  printf("PORTS-OK %s\n", name);
  return 0;
}

int main(int argc, char **argv) {
  const char *name;
  if (argc != 2) {
    fprintf(stderr, "usage: superfriendo-ports <case>\n");
    return 2;
  }
  name = argv[1];
  if (strcmp(name, "irq_v_only") == 0) return timer_case(name, 0x20u, 2u, 4u);
  if (strcmp(name, "irq_h_only") == 0) return timer_case(name, 0x10u, 701u, 0xFFFFu);
  if (strcmp(name, "irq_hv_control") == 0) return timer_case(name, 0x30u, 2u, 4u);
  fprintf(stderr, "superfriendo-ports: unknown case %s\n", name);
  return 2;
}
