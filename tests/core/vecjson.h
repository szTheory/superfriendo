/*
 * vecjson.h - the strict JSON-subset parser of the CPU vector files (plan 02-04; D-21; no dependency).
 *
 * The oracle files (our own mini vectors now, third-party single-step vectors later) are regular generated
 * JSON, one test per physical line. This parser accepts only that shape and refuses everything else, so a
 * malformed or hostile line is an error with a column, never a silent skip and never a truncation.
 *
 * Grammar of one line (ASCII, no CR; the caller splits the file at LF):
 *   line    := [ "[" ] test [ "," | "]" ]               a leading "[" and a trailing "," or "]" are the only
 *                                                         framing tolerated; nothing may follow them
 *   test    := "{" "name" ":" STR "," "initial" ":" state "," "final" ":" state "," "cycles" ":" cycles "}"
 *   state   := "{" "pc" ":" N "," "s" ":" N "," "p" ":" N "," "a" ":" N "," "x" ":" N "," "y" ":" N ","
 *              "dbr" ":" N "," "d" ":" N "," "pbr" ":" N "," "e" ":" N "," "ram" ":" ram "}"
 *   ram     := "[" [ pair { "," pair } ] "]"            pair := "[" ADDR "," VAL "]"
 *   cycles  := "[" [ cycle { "," cycle } ] "]"          cycle := "[" (ADDR | null) "," (VAL | null) "," PINS "]"
 *   N       := unsigned decimal (no sign, no leading zero except "0")
 *   STR     := '"' printable ASCII without '"' or '\' '"'      (no escapes), at most 64 characters
 *   PINS    := '"' 8 characters '"' in the order VDA VPA VPB r/w E M X MLB: d p v, then r or w (or - for the
 *              WAI/STP placeholder cycle), then e m x l; each of the other positions is its letter or '-'
 * Object keys come in exactly the order above. Only spaces (0x20) separate tokens. `null` is accepted only in
 * the address and value slots of a cycle.
 * Ranges: pc, s, a, x, y, d at most 65535; p, dbr, pbr at most 255; e is 0 or 1; addresses below 2^24; values
 * at most 255.
 * Limits (static buffers in the caller's vec_test, a longer input is an error and is never truncated):
 *   line at most 1 MiB, ram at most 4096 entries per state, cycles at most 16384.
 *
 * Every refusal is a static string "vec.ID" and *col receives the 1-based column of the offending byte;
 * success returns NULL.
 */
#ifndef SUPERFRIENDO_VECJSON_H
#define SUPERFRIENDO_VECJSON_H

#include <stddef.h>
#include <stdint.h>

#define VEC_MAX_LINE (1024u * 1024u)
#define VEC_MAX_RAM 4096u
#define VEC_MAX_CYCLES 16384u
#define VEC_NAME_MAX 64u

#define VEC_NULL_ADDR 0xFFFFFFFFu
#define VEC_NULL_VALUE (-1)
/* pins field of a cycle: the pin byte of the trace record in bits 0-7 (bit0 d, bit1 p, bit2 v, bit3 write,
 * bit4 e, bit5 m, bit6 x, bit7 l); VEC_PINS_NORW is set when the r/w position is '-' (the placeholder). */
#define VEC_PINS_NORW 0x100u

typedef struct vec_state {
  uint32_t pc, s, p, a, x, y, dbr, d, pbr, e;
  uint32_t ram_count;
  uint32_t ram_addr[VEC_MAX_RAM];
  uint8_t ram_val[VEC_MAX_RAM];
} vec_state;

typedef struct vec_cycle {
  uint32_t addr; /* VEC_NULL_ADDR for null */
  int16_t value; /* VEC_NULL_VALUE for null */
  uint16_t pins;
} vec_cycle;

typedef struct vec_test {
  char name[VEC_NAME_MAX + 1u];
  vec_state initial;
  vec_state final;
  uint32_t cycle_count;
  vec_cycle cycles[VEC_MAX_CYCLES];
} vec_test;

/* Parse one line of `len` bytes (no LF). Returns NULL on success or a static refusal id with *col set. */
const char *vec_parse_line(const uint8_t *buf, size_t len, vec_test *out, size_t *col);

#endif /* SUPERFRIENDO_VECJSON_H */
